// CvCalibration.hpp - CV Voice auto-calibration (cvtools/docs/calibration.md):
// sweep the pitch socket over kCalSteps voltages, record the VCO's audio
// coming back on the sidechain input, detect its pitch at each step, fit
// log2(Hz) = a * V + b and turn that into a VCO profile (volts per octave =
// 1 / a, Hz at 0 V = 2^b). Afterwards it plays root - fifth - octave with the
// new tuning (done) or one low note (failed), so a host without the editor
// still tells the result.
//
// Threads: process() runs on the audio thread and only records. When a step's
// recording is full it raises analysisPending(); the background thread then
// calls analyze() (pitch detection, not real-time safe) and the audio thread
// moves on at its next block. No locks: the recording belongs to whichever side
// the pending flag says.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvPitchDetect.hpp"
#include "CvVcoProfiles.hpp"

#include <atomic>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstdint>
#include <vector>

namespace maquina::cv {

constexpr int kCalSteps = 5;
constexpr float kCalVolts[kCalSteps] = {-1.f, 0.f, 1.f, 2.f, 3.f};
constexpr double kCalSettleSec = 0.30;  // VCO + the audio round trip (output and input latency)
constexpr double kCalMeasureSec = 0.40; // recording per step
constexpr float kCalMinRms = 0.003f;    // about -50 dBFS: below = no signal
constexpr float kCalMaxErrorCents = 20.f;
constexpr float kCalMinVpo = 0.5f, kCalMaxVpo = 2.f;

// Calibration State readout (stored nowhere; append only for host menus).
enum class CalState : int { Idle = 0, Running, Done, NoSignal, Unstable, OutOfRange, Count };

struct CalFit {
    CalState state = CalState::Idle;
    float voltsPerOct = 1.f, hzAt0V = 0.f, maxErrorCents = 0.f;
    int points = 0;
};

// Least squares log2(hz) = a * v + b over the points with hz > 0.
inline CalFit fitCalibration(const float *volts, const float *hz, int n)
{
    CalFit f;
    double sv = 0, sy = 0, svv = 0, svy = 0;
    for (int i = 0; i < n; ++i)
        if (hz[i] > 0.f) {
            const double v = volts[i], y = std::log2(double(hz[i]));
            sv += v; sy += y; svv += v * v; svy += v * y;
            ++f.points;
        }
    if (f.points < 3) {
        f.state = CalState::NoSignal;
        return f;
    }
    const double np = f.points, den = np * svv - sv * sv;
    if (std::fabs(den) < 1e-12) {
        f.state = CalState::Unstable;
        return f;
    }
    const double a = (np * svy - sv * sy) / den, b = (sy - a * sv) / np;
    for (int i = 0; i < n; ++i)
        if (hz[i] > 0.f) {
            const double err = (std::log2(double(hz[i])) - (a * volts[i] + b)) * 1200.0;
            f.maxErrorCents = std::fmax(f.maxErrorCents, float(std::fabs(err)));
        }
    if (!(a > 0.0)) {
        f.state = CalState::OutOfRange;
        return f;
    }
    f.voltsPerOct = float(1.0 / a);
    f.hzAt0V = float(std::exp2(b));
    if (f.voltsPerOct < kCalMinVpo || f.voltsPerOct > kCalMaxVpo) f.state = CalState::OutOfRange;
    else if (f.maxErrorCents > kCalMaxErrorCents) f.state = CalState::Unstable;
    else f.state = CalState::Done;
    return f;
}

class CalibrationRun {
public:
    // What CV Voice sends while a run (or its result tune) is going.
    struct Output {
        bool active = false;
        float volts = 0.f;  // socket volts (no tuning applied)
        bool gate = false;
    };

    // Not real-time safe (allocates): activate / sample rate change.
    void prepare(double sampleRate)
    {
        // an analysis in flight reads fRec: let it finish (2 s at most)
        for (int i = 0; i < 2000 && fPending.load(std::memory_order_acquire); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        fPending.store(false, std::memory_order_release);
        fRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        fRec.assign(size_t(fRate * kCalMeasureSec), 0.f);
        cancel();
    }

    // Audio thread. rootNote/profileTune: how the result tune is tuned.
    void start(int rootNote, bool profileTune)
    {
        if (fRec.empty() || fPending.load(std::memory_order_acquire)) return;
        fRoot = rootNote;
        fTune = profileTune;
        for (float &h : fHz) h = 0.f;
        fRms = 0.f;
        fStep = 0;
        fPhase = Phase::Settle;
        fCount = 0;
        fState = CalState::Running;
        fFit = {};
        fResultReady = false;
    }

    void cancel()
    {
        if (fPhase != Phase::Analyse) fPhase = Phase::Off; // an analysis in flight finishes, then stops
        else fCancelAfter = true;
        if (fState == CalState::Running) fState = CalState::Idle;
    }

    // Audio thread, once per block. in: the sidechain (mono), may be null.
    Output process(const float *in, uint32_t frames) { return process(in, nullptr, frames); }

    // Stereo sidechain: the two channels mixed (either may be null).
    Output process(const float *inL, const float *inR, uint32_t frames)
    {
        Output o;
        switch (fPhase) {
        case Phase::Off: return o;
        case Phase::Settle:
            o = {true, kCalVolts[fStep], true};
            fCount += frames;
            if (fCount >= uint64_t(fRate * kCalSettleSec)) { fPhase = Phase::Record; fCount = 0; }
            return o;
        case Phase::Record: {
            o = {true, kCalVolts[fStep], true};
            const size_t room = fRec.size() - size_t(fCount);
            const size_t take = frames < room ? frames : room;
            for (size_t i = 0; i < take; ++i)
                fRec[size_t(fCount) + i] = inL && inR ? 0.5f * (inL[i] + inR[i]) : inL ? inL[i] : inR ? inR[i] : 0.f;
            fCount += take;
            if (size_t(fCount) >= fRec.size()) {
                fPhase = Phase::Analyse;
                fPending.store(true, std::memory_order_release);
            }
            return o;
        }
        case Phase::Analyse:
            o = {true, kCalVolts[fStep], true};
            if (fPending.load(std::memory_order_acquire)) return o; // background thread busy
            if (fCancelAfter) { fCancelAfter = false; fPhase = Phase::Off; return {}; }
            if (++fStep < kCalSteps) { fPhase = Phase::Settle; fCount = 0; return o; }
            finish();
            return result(frames);
        case Phase::Result: return result(frames);
        }
        return o;
    }

    // Background thread: the pitch of the step just recorded.
    bool analysisPending() const { return fPending.load(std::memory_order_acquire); }
    void analyze()
    {
        if (!fPending.load(std::memory_order_acquire)) return;
        const float rms = rmsOf(fRec.data(), fRec.size());
        fRms = std::fmax(fRms, rms);
        fHz[fStep] = rms >= kCalMinRms ? detectPitch(fRec.data(), fRec.size(), fRate) : 0.f;
        fLastHz = fHz[fStep];
        fPending.store(false, std::memory_order_release);
    }

    // Readouts (any thread; plain values, a stale read is harmless).
    CalState state() const { return fState; }
    int step() const { return fPhase == Phase::Off || fPhase == Phase::Result ? (fState == CalState::Done ? kCalSteps : 0) : fStep + 1; }
    float lastHz() const { return fLastHz; }
    const CalFit &fit() const { return fFit; }
    bool running() const { return fPhase != Phase::Off; }

    // A finished, good run whose profile the background thread should save.
    bool takeResult(CalFit &out)
    {
        if (!fResultReady.load(std::memory_order_acquire)) return false;
        out = fFit;
        fResultReady.store(false, std::memory_order_release);
        return true;
    }

private:
    enum class Phase { Off, Settle, Record, Analyse, Result };

    void finish()
    {
        fFit = fitCalibration(kCalVolts, fHz, kCalSteps);
        if (fFit.state == CalState::NoSignal && fRms >= kCalMinRms) fFit.state = CalState::Unstable; // signal, no clear pitch
        fState = fFit.state;
        if (fState == CalState::Done) {
            VcoProfile p;
            p.used = true;
            p.voltsPerOct = fFit.voltsPerOct;
            p.hzAt0V = fFit.hzAt0V;
            fTuning = profileTuning(p, fRoot, fTune);
            fResultReady.store(true, std::memory_order_release);
        }
        fPhase = Phase::Result;
        fCount = 0;
    }

    // Done: root, fifth, octave (200 ms each, 50 ms gaps) with the new tuning.
    // Failed: the root an octave down, 600 ms, untuned.
    Output result(uint32_t frames)
    {
        const uint64_t t = fCount;
        fCount += frames;
        const uint64_t note = uint64_t(fRate * 0.25), on = uint64_t(fRate * 0.20);
        if (fState == CalState::Done) {
            static constexpr float kSemis[3] = {0.f, 7.f, 12.f};
            const uint64_t i = t / note;
            if (i >= 3) { fPhase = Phase::Off; return {}; }
            return {true, kSemis[i] / 12.f * fTuning.scale + fTuning.offsetVolts, t % note < on};
        }
        if (t >= uint64_t(fRate * 0.6)) { fPhase = Phase::Off; return {}; }
        return {true, -1.f, true};
    }

    double fRate = 48000.0;
    std::vector<float> fRec;
    std::atomic<bool> fPending{false};
    std::atomic<bool> fResultReady{false};
    bool fCancelAfter = false;
    Phase fPhase = Phase::Off;
    CalState fState = CalState::Idle;
    int fStep = 0;
    uint64_t fCount = 0;
    float fHz[kCalSteps] = {};
    float fRms = 0.f;
    float fLastHz = 0.f;
    int fRoot = 48;
    bool fTune = true;
    CalFit fFit;
    PitchTuning fTuning;
};

} // namespace maquina::cv
