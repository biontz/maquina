// EsOutEngine.hpp - ES Out's signal generation, free of the plugin framework so
// it can be unit-tested (tests/test_esout.cpp decodes its output again).
//
// One ES Out instance drives one ES-3 stereo pair:
//   - the ES-5 pair (HardwareSetup::es5Pair): the ES-5 stream with the ES-5's own
//     gates (GT1), the ESX-8GT and ESX-8CV connectors, safe or full mode;
//   - any other pair: two calibrated CV outputs (ES-3 sockets 2p+1, 2p+2).
// Values come from the CvBus, or from a test mode.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvBus.hpp"
#include "CvSockets.hpp"
#include "EsEncoders.hpp"

#include <cmath>
#include <cstdint>

namespace maquina::cv {

enum class TestMode : int {
    Off = 0,    // values from the CV plugins (normal use)
    Dc,         // every CV socket at the test voltage, every gate on if it is >= 2.5 V
    Walk,       // socket 1..8 of every group high in turn, 0.5 s each (bit order, wiring)
    Ramp,       // every CV socket: slow triangle -5..+5 V over 8 s
    PairFinder, // ES-5 gate walk on one ES-3 pair at a time, 8 s per pair
    Tone,       // 440 Hz sine at -12 dB on both channels (host / routing check)
    Count
};

constexpr int kNumTestModes = int(TestMode::Count);

class EsOutEngine {
public:
    // Not real-time safe to call while process() runs: the plugin swaps setups
    // between blocks (see Plugin.cpp).
    void setSetup(const HardwareSetup &hw) { fHw = hw; }
    const HardwareSetup &setup() const { return fHw; }

    void setPair(int pair) { fPair = pair < 0 ? 0 : pair > 3 ? 3 : pair; }
    int pair() const { return fPair; }
    void setTest(TestMode m, float volts)
    {
        fTest = m;
        fTestVolts = volts;
    }

    bool isEs5Pair() const { return fHw.es5Pair == fPair; }

    // Pair the finder is testing at time t (0..3).
    static int finderPair(double t) { return int(std::floor(t / 8.0)) & 3; }

    void reset()
    {
        fPrev[0] = fPrev[1] = 0.f;
        for (float &c : fCvPrev) c = 0.f;
        fCvEnc.reset();
    }

    // Render one block. t = seconds on a clock shared by all instances
    // (CLOCK_MONOTONIC), so test patterns run in step on every pair.
    void process(const CvBus &bus, float *outL, float *outR, uint32_t frames, double t)
    {
        if (fTest == TestMode::Tone) {
            for (uint32_t i = 0; i < frames; ++i) {
                outL[i] = outR[i] = 0.25f * float(std::sin(6.283185307179586 * 440.0 * fTonePhase));
                fTonePhase += 1.0 / 48000.0;
            }
            fTonePhase -= std::floor(fTonePhase * 440.0) / 440.0;
            return;
        }
        if (fTest == TestMode::PairFinder) {
            if (finderPair(t) == fPair)
                renderEs5(bus, outL, outR, frames, t);
            else
                for (uint32_t i = 0; i < frames; ++i) outL[i] = outR[i] = 0.f;
            return;
        }
        if (isEs5Pair())
            renderEs5(bus, outL, outR, frames, t);
        else
            renderCvPair(bus, outL, outR, frames, t);
    }

private:
    // Target value of a socket for this block: volts (CV) or 0/1 (gate).
    float source(const CvBus &bus, int socket, double t, bool &smooth) const
    {
        const SocketInfo in = socketInfo(socket);
        smooth = false;
        switch (fTest) {
        case TestMode::Off: {
            float v;
            bus.readSlot(socket, v, smooth);
            return v;
        }
        case TestMode::Dc:
            return in.kind == SocketKind::Cv ? fTestVolts : (fTestVolts >= 2.5f ? 1.f : 0.f);
        case TestMode::Walk: {
            const bool on = (int(std::floor(t * 2.0)) & 7) == in.channel;
            return in.kind == SocketKind::Cv ? (on ? 5.f : 0.f) : (on ? 1.f : 0.f);
        }
        case TestMode::Ramp: {
            smooth = true;
            const double ph = std::fmod(t, 8.0) / 8.0; // triangle -5..+5 V
            return in.kind == SocketKind::Cv ? float(ph < 0.5 ? -5.0 + 20.0 * ph : 15.0 - 20.0 * ph) : 0.f;
        }
        case TestMode::PairFinder:
            return in.kind == SocketKind::Gate && (int(std::floor(t)) & 7) == in.channel ? 1.f : 0.f;
        default:
            return 0.f;
        }
    }

    void renderCvPair(const CvBus &bus, float *outL, float *outR, uint32_t frames, double t)
    {
        float *out[2] = {outL, outR};
        for (int ch = 0; ch < 2; ++ch) {
            const int socket = kEs3First + fPair * 2 + ch;
            bool smooth;
            const float target = voltsToUnits(socket, source(bus, socket, t, smooth), fHw);
            rampOrStep(out[ch], frames, fPrev[ch], target, smooth);
            fPrev[ch] = target;
        }
    }

    uint8_t gateByte(const CvBus &bus, int firstSocket, double t) const
    {
        bool g[8];
        for (int i = 0; i < 8; ++i) {
            bool smooth;
            g[i] = source(bus, firstSocket + i, t, smooth) >= 0.5f;
        }
        return gatesToByte(g, fHw.gateMsbFirst);
    }

    void renderEs5(const CvBus &bus, float *outL, float *outR, uint32_t frames, double t)
    {
        uint8_t h[kEs5Headers] = {};
        // GT1 = the ES-5's own gate jacks; an ESX-8GT on GT1 mirrors them (and its
        // sockets are the ones the menu shows), else they are the ES-5 Gate sockets.
        h[0] = gateByte(bus, fHw.esx8GtHeader == 1 ? kEsx8GtFirst : kEs5GateFirst, t);
        if (fHw.esx8GtHeader >= 2 && fHw.esx8GtHeader <= 6) h[fHw.esx8GtHeader - 1] = gateByte(bus, kEsx8GtFirst, t);

        const int cvHeader = fHw.esx8CvHeader;
        const bool haveCv = cvHeader >= 2 && cvHeader <= 6 && cvHeader != fHw.esx8GtHeader;
        float target[8] = {};
        bool smooth[8] = {};
        if (haveCv)
            for (int i = 0; i < 8; ++i) target[i] = voltsToUnits(kEsx8CvFirst + i, source(bus, kEsx8CvFirst + i, t, smooth[i]), fHw);

        for (uint32_t s = 0; s < frames; ++s) {
            if (haveCv) {
                const float a = float(s + 1) / float(frames);
                float codes[8];
                for (int i = 0; i < 8; ++i) codes[i] = smooth[i] ? fCvPrev[i] + (target[i] - fCvPrev[i]) * a : target[i];
                h[cvHeader - 1] = fCvEnc.next(codes);
            }
            const StereoSample o = fHw.es5SafeMode ? es5EncodeSafe(h) : es5Encode(h);
            outL[s] = o.l;
            outR[s] = o.r;
        }
        if (haveCv)
            for (int i = 0; i < 8; ++i) fCvPrev[i] = target[i];
    }

    static void rampOrStep(float *out, uint32_t frames, float from, float to, bool smooth)
    {
        if (!smooth || frames == 0) {
            for (uint32_t i = 0; i < frames; ++i) out[i] = to;
            return;
        }
        const float step = (to - from) / float(frames);
        for (uint32_t i = 0; i < frames; ++i) out[i] = from + step * float(i + 1);
    }

    HardwareSetup fHw{};
    int fPair = 3;
    TestMode fTest = TestMode::Off;
    float fTestVolts = 0.f;
    double fTonePhase = 0.0; // seconds (440 Hz at 48 kHz; only a routing check)
    float fPrev[2] = {0.f, 0.f};
    float fCvPrev[8] = {};
    Esx8CvEncoder fCvEnc;
};

} // namespace maquina::cv
