// CvClockEngine.hpp - CV Clock: 4 clock outputs (bars to 48 ppqn, triplets,
// width, swing, offset) plus Reset and Run gates, locked to the host transport
// or to an internal tempo, sent to sockets of the user's choice through the
// CvBus.
//
// Positions are in quarter notes. Steps are worked out from the transport
// position every block, so the clocks stay in place across loops and jumps.
// The bus carries one value per block: a pulse starts in the block where its
// step begins, lasts at least one block, and has a low block before it, so at
// 120 BPM and 128-frame blocks everything up to 48 ppqn comes out clean.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvBus.hpp"
#include "CvSockets.hpp"
#include "CvWrite.hpp"

#include <cmath>
#include <cstdint>

namespace maquina::cv {

enum class ClockRate : int {
    Bars4 = 0, Bars2, Bar1, Half, Quarter, Eighth, Sixteenth, ThirtySecond,
    QuarterT, EighthT, SixteenthT, Ppqn24, Ppqn48, Count
};
constexpr int kNumClockRates = int(ClockRate::Count);
constexpr int kClockOutputs = 4;

enum class ClockSource : int { Host = 0, Internal, Count };

// Step length in quarter notes (bar rates use the bar length).
inline double clockStepQuarters(ClockRate r, double barQuarters)
{
    switch (r) {
    case ClockRate::Bars4: return 4.0 * barQuarters;
    case ClockRate::Bars2: return 2.0 * barQuarters;
    case ClockRate::Bar1: return barQuarters;
    case ClockRate::Half: return 2.0;
    case ClockRate::Quarter: return 1.0;
    case ClockRate::Eighth: return 0.5;
    case ClockRate::Sixteenth: return 0.25;
    case ClockRate::ThirtySecond: return 0.125;
    case ClockRate::QuarterT: return 2.0 / 3.0;
    case ClockRate::EighthT: return 1.0 / 3.0;
    case ClockRate::SixteenthT: return 1.0 / 6.0;
    case ClockRate::Ppqn24: return 1.0 / 24.0;
    case ClockRate::Ppqn48: return 1.0 / 48.0;
    default: return 1.0;
    }
}

struct ClockOutput {
    int socket = kSocketOff;
    ClockRate rate = ClockRate::Sixteenth;
    float width = 50.f;  // % of the step
    float swing = 50.f;  // % (50 = straight, 66.7 = triplet feel, max 75): delays every 2nd step
    float shift = 0.f;   // % of a step the pulses come later (0..99): offset clocks
};

struct ClockSettings {
    ClockSource source = ClockSource::Host;
    float bpm = 120.f;       // internal tempo (also used when the host sends none)
    bool run = false;        // internal transport
    int resetOut = kSocketOff;
    int runOut = kSocketOff;
    bool resetOnJump = true; // reset pulse when the host position jumps (loops, relocation)
    float cvGateVolts = 5.f;
    float resetMs = 10.f;
    ClockOutput clk[kClockOutputs];
};

// What the plugin passes in from the host each block.
struct ClockTransport {
    bool playing = false;
    bool bbtValid = false;
    double quarters = 0.0;     // position at the block start, in quarter notes
    double barQuarters = 4.0;  // bar length in quarter notes
    double bpm = 0.0;          // quarter notes per minute (0 = unknown)
};

class CvClockEngine {
public:
    ClockSettings s;

    void reset()
    {
        fWasRunning = false;
        fIntPos = 0.0;
        for (int i = 0; i < kClockOutputs; ++i) fPulse[i].clear();
        fResetPulse.clear();
    }

    // Step index at position q (quarters) for an output, with swing and offset.
    static int64_t stepIndex(const ClockOutput &c, double q, double barQuarters)
    {
        const double p = clockStepQuarters(c.rate, barQuarters);
        const double sh = c.shift < 0.f ? 0.0 : c.shift > 99.f ? 0.99 : double(c.shift) / 100.0;
        const double x = q / p - sh;
        const int64_t pair = int64_t(std::floor(x / 2.0));
        const double within = x - 2.0 * double(pair); // 0..2 steps
        return pair * 2 + (within >= 2.0 * swingFraction(c) ? 1 : 0);
    }

    // Start of the odd step within a pair, as a fraction of the pair (0.5 = straight).
    static double swingFraction(const ClockOutput &c)
    {
        const double s = c.swing < 50.f ? 50.0 : c.swing > 75.f ? 75.0 : double(c.swing);
        return s / 100.0;
    }

    void process(CvBus &bus, uint32_t frames, double sampleRate, const ClockTransport &t)
    {
        // Where are we, how fast, and are we running?
        const bool hostClock = s.source == ClockSource::Host && t.bbtValid;
        const double bpm = hostClock && t.bpm > 0.0 ? t.bpm : double(s.bpm < 1.f ? 1.f : s.bpm);
        const bool running = s.source == ClockSource::Host ? t.playing : s.run;
        const double barQ = hostClock && t.barQuarters > 0.0 ? t.barQuarters : 4.0;
        const double blockQ = double(frames) / sampleRate * bpm / 60.0;
        fBpmUsed = float(bpm);

        double q0;
        bool restart = false;
        if (hostClock) {
            q0 = t.quarters;
            if (running && fWasRunning && s.resetOnJump && std::fabs(q0 - fExpected) > 1e-3 + 0.5 * blockQ) restart = true;
        } else {
            if (running && !fWasRunning) fIntPos = 0.0;
            q0 = fIntPos;
            if (running) fIntPos += blockQ;
        }
        const double q1 = q0 + blockQ;
        fExpected = q1;

        const bool started = running && !fWasRunning;
        if (started || restart) {
            fResetPulse.trigger(uint32_t(double(s.resetMs) * 0.001 * sampleRate));
            for (int i = 0; i < kClockOutputs; ++i) fLastStep[i] = stepIndex(s.clk[i], q0 - 1e-9, barQ);
        }

        bool clk[kClockOutputs] = {};
        for (int i = 0; i < kClockOutputs; ++i) {
            const ClockOutput &c = s.clk[i];
            if (!running) {
                fPulse[i].clear();
                continue;
            }
            const int64_t step = stepIndex(c, q1 - 1e-9, barQ);
            if (step != fLastStep[i]) {
                // Length of this step (swing makes the two steps of a pair differ).
                const double p = clockStepQuarters(c.rate, barQ);
                const double sw = swingFraction(c);
                const double lenQ = (step & 1) ? 2.0 * p * (1.0 - sw) : 2.0 * p * sw;
                const double w = c.width < 1.f ? 0.01 : c.width > 99.f ? 0.99 : double(c.width) / 100.0;
                fPulse[i].trigger(uint32_t(w * std::fmin(lenQ, p) * 60.0 / bpm * sampleRate));
                fLastStep[i] = step;
            }
            clk[i] = fPulse[i].next(frames);
        }
        const bool rst = fResetPulse.next(frames);
        fWasRunning = running;

        for (int i = 0; i < kClockOutputs; ++i) {
            fOut[i].follow(bus, s.clk[i].socket);
            writeGate(bus, s.clk[i].socket, clk[i], s.cvGateVolts);
            fState[i] = clk[i];
        }
        fOut[kClockOutputs].follow(bus, s.resetOut);
        fOut[kClockOutputs + 1].follow(bus, s.runOut);
        writeGate(bus, s.resetOut, rst, s.cvGateVolts);
        writeGate(bus, s.runOut, running, s.cvGateVolts);
        fResetState = rst;
        bus.heartbeat();
    }

    float bpmUsed() const { return fBpmUsed; }
    bool clockState(int i) const { return fState[i]; }
    bool resetState() const { return fResetState; }
    bool running() const { return fWasRunning; }

private:
    bool fWasRunning = false;
    double fIntPos = 0.0;
    double fExpected = 0.0;
    float fBpmUsed = 120.f;
    int64_t fLastStep[kClockOutputs] = {};
    BlockPulse fPulse[kClockOutputs];
    BlockPulse fResetPulse;
    bool fState[kClockOutputs] = {};
    bool fResetState = false;
    OutputSocket fOut[kClockOutputs + 2];
};

} // namespace maquina::cv
