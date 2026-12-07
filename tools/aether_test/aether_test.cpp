// aether_test - DSP & host verification for Maquina Aether and Maquina Aether FX.
// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "AetherEngine.hpp"
#include "AetherHost.hpp"
#include "VoiceTables.generated.hpp"

using namespace maquina;
using namespace maquina::aether;

namespace {

int gFail = 0;

void check(bool ok, const char* name, const char* detail = "")
{
    std::printf("  %-52s %s%s%s\n", name, ok ? "ok" : "FAIL", detail[0] ? "  " : "", detail);
    if (!ok) ++gFail;
}

float rmsOf(const std::vector<float>& x, size_t start = 0, size_t end = 0)
{
    if (end == 0 || end > x.size()) end = x.size();
    if (start >= end) return 0.f;
    double s = 0.0;
    for (size_t i = start; i < end; ++i) s += double(x[i]) * double(x[i]);
    return float(std::sqrt(s / double(end - start)));
}

float peakOf(const std::vector<float>& x, size_t start = 0, size_t end = 0)
{
    if (end == 0 || end > x.size()) end = x.size();
    float p = 0.f;
    for (size_t i = start; i < end; ++i) p = std::max(p, std::fabs(x[i]));
    return p;
}

bool allFinite(const std::vector<float>& x)
{
    for (float v : x)
        if (!std::isfinite(v)) return false;
    return true;
}

// Peak Hann-windowed DFT magnitude across a narrow frequency band [fLo, fHi]
double bandMag(const std::vector<float>& x, size_t start, size_t len, double fLo, double fHi)
{
    double best = 0.0;
    for (double freqHz = fLo; freqHz <= fHi; freqHz += 2.0) {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < len && start + i < x.size(); ++i) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * double(i) / double(len));
            const double ph = 2.0 * M_PI * freqHz * double(i) / kRate;
            re += w * x[start + i] * std::cos(ph);
            im -= w * x[start + i] * std::sin(ph);
        }
        best = std::max(best, std::sqrt(re * re + im * im) / double(len));
    }
    return best;
}

void renderSynth(Engine& e, int frames, std::vector<float>& L, std::vector<float>& R)
{
    L.resize(size_t(frames));
    R.resize(size_t(frames));
    for (int i = 0; i < frames; i += kMaxBlock) {
        const int n = std::min(kMaxBlock, frames - i);
        e.render(nullptr, nullptr, L.data() + i, R.data() + i, n);
    }
}

void renderFx(Engine& e, const std::vector<float>& inL, const std::vector<float>& inR,
              std::vector<float>& L, std::vector<float>& R)
{
    const int frames = int(inL.size());
    L.resize(size_t(frames));
    R.resize(size_t(frames));
    for (int i = 0; i < frames; i += kMaxBlock) {
        const int n = std::min(kMaxBlock, frames - i);
        e.render(inL.data() + i, inR.data() + i, L.data() + i, R.data() + i, n);
    }
}

const VoiceDef& voiceById(const char* id)
{
    for (const auto& v : k_voices)
        if (!std::strcmp(v.id, id)) return v;
    std::fprintf(stderr, "missing voice %s\n", id);
    std::abort();
}

int paramIdx(const VoiceDef& d, const char* sym)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, sym)) return int(i);
    return -1;
}

} // namespace

int main()
{
    std::printf("== aether_test\n");

    // 1. All synth algorithms (shimmer Off & On): finite, non-silent, stereo
    for (int a = 0; a < kNumAlgos; ++a) {
        for (int shm = 0; shm < 2; ++shm) {
            Engine e(17, false);
            Params p;
            p.algorithm = a;
            p.shimmerOn = (shm != 0);
            p.shimmerMix = 0.55f;
            p.attackSec = 0.01f;
            e.setParams(p);
            e.setNote(48.f, 0.9f, true);
            std::vector<float> L, R;
            renderSynth(e, 48000, L, R);
            const float rL = rmsOf(L, 4800), rR = rmsOf(R, 4800);
            const float pk = std::max(peakOf(L), peakOf(R));
            char label[80], det[80];
            std::snprintf(label, sizeof label, "algo %d (%s) shimmer=%s", a, algoInfo(a).name, shm ? "On" : "Off");
            std::snprintf(det, sizeof det, "rms=%.3f/%.3f peak=%.3f", rL, rR, pk);
            check(allFinite(L) && allFinite(R) && rL > 0.02f && rR > 0.02f && pk <= 1.05f, label, det);
        }
    }

    // 2. Shimmer bypass: shimmerOn == false is bit-identical regardless of shimmer controls
    {
        std::vector<float> L0, R0, L1, R1;
        for (int run = 0; run < 2; ++run) {
            Engine e(42, false);
            Params p;
            p.algorithm = 3;
            p.shimmerOn = false;
            p.shimmerMix = run ? 1.0f : 0.0f;
            p.shimmerPitchSemi = run ? -12.f : 12.f;
            p.shimmerDecay = run ? 1.0f : 0.1f;
            p.attackSec = 0.01f;
            e.setParams(p);
            e.setNote(60.f, 1.0f, true);
            renderSynth(e, 24000, run ? L1 : L0, run ? R1 : R0);
        }
        bool same = (L0 == L1) && (R0 == R1);
        check(same, "shimmer Off: bit-identical zero-CPU bypass");
    }

    // 3. Shimmer +12 st octave pitch-shift verification (220 Hz sine -> energy at 440 Hz in wet tail)
    {
        Engine e(7, true);
        Params p;
        p.isFx = true;
        p.mix = 0.0f; // pure shimmer alone!
        p.field = 0.0f;
        p.fuse = 0.0f;
        p.shimmerOn = true;
        p.shimmerMix = 0.85f;
        p.shimmerPitchSemi = 12.f;
        p.shimmerDecay = 0.80f;
        p.shimmerToneHz = 6000.f;
        e.setParams(p);

        const int N = 48000 * 2;
        std::vector<float> inL(N, 0.f), inR(N, 0.f), outL, outR;
        // 0.6 s of pure 220 Hz sine, followed by 1.4 s of silence so we inspect the wet shimmer tail
        for (int i = 0; i < 28800; ++i) {
            const float s = 0.5f * std::sin(kTwoPi * 220.f * float(i) / kRateF);
            inL[i] = inR[i] = s;
        }
        renderFx(e, inL, inR, outL, outR);
        const double e220 = bandMag(outL, 38000, 16384, 210.0, 230.0);
        const double e440 = bandMag(outL, 38000, 16384, 420.0, 460.0);
        const double e880 = bandMag(outL, 38000, 16384, 850.0, 910.0);
        char det[96];
        std::snprintf(det, sizeof det, "tail 220Hz=%.4f 440Hz=%.4f 880Hz=%.4f", e220, e440, e880);
        check(allFinite(outL) && e440 > 0.008 && e880 > 0.001,
              "shimmer +12st cascades +1oct & +2oct in tail", det);
    }

    // 4. Mid-stream shimmer toggle click-free check
    {
        Engine e(11, false);
        Params p;
        p.algorithm = 2;
        p.drone = true;
        p.attackSec = 0.005f;
        p.shimmerOn = false;
        p.shimmerMix = 0.6f;
        e.setParams(p);
        std::vector<float> L(48000), R(48000);
        for (int i = 0; i < 48000; i += kMaxBlock) {
            if (i == 16000) { p.shimmerOn = true; e.setParams(p); }
            if (i == 32000) { p.shimmerOn = false; e.setParams(p); }
            e.render(nullptr, nullptr, L.data() + i, R.data() + i, kMaxBlock);
        }
        float maxStepOn = 0.f, maxStepOff = 0.f;
        for (int i = 15990; i < 16100; ++i) maxStepOn = std::max(maxStepOn, std::fabs(L[i] - L[i - 1]));
        for (int i = 31990; i < 32100; ++i) maxStepOff = std::max(maxStepOff, std::fabs(L[i] - L[i - 1]));
        char det[80];
        std::snprintf(det, sizeof det, "maxDelta on=%.3f off=%.3f", maxStepOn, maxStepOff);
        check(allFinite(L) && maxStepOn < 0.35f && maxStepOff < 0.35f, "shimmer mid-stream toggle click-free", det);
    }

    // 5. 30-second extreme feedback + Hilbert shift + Shimmer stability stress test
    {
        Engine e(99, false);
        Params p;
        p.algorithm = 1;
        p.drone = true;
        p.morph = 0.95f;
        p.warp = 1.0f;
        p.fuse = 1.0f;
        p.feed = 1.0f;
        p.cell = 1.0f;
        p.form = 1.0f;
        p.mix = 0.85f;
        p.shimmerOn = true;
        p.shimmerMix = 0.90f;
        p.shimmerDecay = 1.0f;
        e.setParams(p);
        float maxPk = 0.f;
        double dcSum = 0.0;
        bool finite = true;
        float bL[kMaxBlock], bR[kMaxBlock];
        const int blocks = (48000 * 30) / kMaxBlock;
        for (int b = 0; b < blocks; ++b) {
            e.render(nullptr, nullptr, bL, bR, kMaxBlock);
            for (int i = 0; i < kMaxBlock; ++i) {
                if (!std::isfinite(bL[i]) || !std::isfinite(bR[i])) finite = false;
                maxPk = std::max(maxPk, std::max(std::fabs(bL[i]), std::fabs(bR[i])));
                dcSum += bL[i];
            }
        }
        const double dc = std::fabs(dcSum / double(blocks * kMaxBlock));
        char det[80];
        std::snprintf(det, sizeof det, "peak=%.3f dc=%.4f", maxPk, dc);
        check(finite && maxPk <= 1.05f && dc < 0.08, "30s extreme feedback + shift + shimmer stability", det);
    }

    // 6. Pre-FX VCA: note-off silences dry (MIX=0), while Processor tail rings out (MIX=0.6); DRONE sustains
    {
        Engine eDry(5, false), eWet(5, false), eDrone(5, false);
        Params p;
        p.algorithm = 0;
        p.attackSec = 0.005f;
        p.releaseSec = 0.05f;
        p.feed = 0.72f;
        p.timeSec = 0.12f;
        p.form = 0.75f;
        p.mix = 0.0f;
        eDry.setParams(p);
        p.mix = 0.65f;
        eWet.setParams(p);
        p.drone = true;
        eDrone.setParams(p);

        std::vector<float> dryL(48000), dryR(48000), wetL(48000), wetR(48000), drL(48000), drR(48000);
        eDry.setNote(60.f, 1.f, true);
        eWet.setNote(60.f, 1.f, true);
        for (int i = 0; i < 48000; i += kMaxBlock) {
            if (i == 9600) { // release at 0.2 s
                eDry.setNote(60.f, 0.f, false);
                eWet.setNote(60.f, 0.f, false);
            }
            eDry.render(nullptr, nullptr, dryL.data() + i, dryR.data() + i, kMaxBlock);
            eWet.render(nullptr, nullptr, wetL.data() + i, wetR.data() + i, kMaxBlock);
            eDrone.render(nullptr, nullptr, drL.data() + i, drR.data() + i, kMaxBlock);
        }
        const float dryTail = rmsOf(dryL, 28800, 48000);
        const float wetTail = rmsOf(wetL, 28800, 48000);
        const float droneRms = rmsOf(drL, 24000, 48000);
        char det[96];
        std::snprintf(det, sizeof det, "dryTail=%.5f wetTail=%.4f drone=%.3f", dryTail, wetTail, droneRms);
        check(dryTail < 0.001f && wetTail > 0.015f && droneRms > 0.05f,
              "pre-FX VCA tails ring out & MODE=DRONE sustains", det);
    }

    // 7. FIELD DJ filter polarity (LP cuts 5 kHz, HP cuts 100 Hz, 0 = flat)
    {
        const int N = 24000;
        std::vector<float> hi(N), lo(N), outL, outR;
        for (int i = 0; i < N; ++i) {
            hi[i] = 0.5f * std::sin(kTwoPi * 5000.f * float(i) / kRateF);
            lo[i] = 0.5f * std::sin(kTwoPi * 100.f * float(i) / kRateF);
        }
        auto runField = [&](const std::vector<float>& in, float fld) {
            Engine e(3, true);
            Params p;
            p.isFx = true;
            p.mix = 0.0f;
            p.field = fld;
            e.setParams(p);
            renderFx(e, in, in, outL, outR);
            return rmsOf(outL, 8000);
        };
        const float hiFlat = runField(hi, 0.0f), hiLp = runField(hi, -0.75f);
        const float loFlat = runField(lo, 0.0f), loHp = runField(lo, +0.75f);
        char det[96];
        std::snprintf(det, sizeof det, "5kHz flat=%.3f lp=%.4f | 100Hz flat=%.3f hp=%.4f", hiFlat, hiLp, loFlat, loHp);
        check(hiLp < hiFlat * 0.15f && loHp < loFlat * 0.15f && hiFlat > 0.3f && loFlat > 0.3f,
              "FIELD DJ filter LP/HP/flat polarity", det);
    }

    // 8. FEED polarity (CCW shifter-only vs CW raw+shifted comb) & FX dry pass-through + Mono + Soft Clip
    {
        const int N = 24000;
        std::vector<float> inL(N), inR(N), outL, outR, ccwL, cwL, dummyR;
        for (int i = 0; i < N; ++i) {
            inL[i] = 0.45f * std::sin(kTwoPi * 440.f * float(i) / kRateF);
            inR[i] = 0.45f * std::cos(kTwoPi * 660.f * float(i) / kRateF);
        }
        // Exact dry pass-through
        {
            Engine e(1, true);
            Params p;
            p.isFx = true;
            p.mix = 0.f; p.field = 0.f; p.fuse = 0.f; p.shimmerOn = false;
            e.setParams(p);
            renderFx(e, inL, inR, outL, outR);
            float maxErr = 0.f;
            for (int i = 0; i < N; ++i)
                maxErr = std::max(maxErr, std::max(std::fabs(outL[i] - inL[i]), std::fabs(outR[i] - inR[i])));
            check(maxErr < 1e-5f, "Aether FX exact dry pass-through (MIX=0)");
        }
        // Mono input mode
        {
            Engine e(1, true);
            Params p;
            p.isFx = true;
            p.mix = 0.f; p.monoIn = true;
            e.setParams(p);
            renderFx(e, inL, inR, outL, outR);
            float diffLR = 0.f;
            for (int i = 0; i < N; ++i) diffLR = std::max(diffLR, std::fabs(outL[i] - outR[i]));
            check(diffLR < 1e-5f, "Aether FX INPUT=MONO sums L+R identically");
        }
        // FEED CCW vs CW differ measurably with CELL active
        {
            Engine e1(1, true), e2(1, true);
            Params p;
            p.isFx = true; p.mix = 1.f; p.cell = 0.55f; p.timeSec = 0.04f; p.form = 0.4f;
            p.feed = -0.65f; e1.setParams(p); renderFx(e1, inL, inR, ccwL, dummyR);
            p.feed = +0.65f; e2.setParams(p); renderFx(e2, inL, inR, cwL, dummyR);
            double diff = 0.0;
            for (int i = 4800; i < N; ++i) diff += std::fabs(ccwL[i] - cwL[i]);
            diff /= double(N - 4800);
            check(diff > 0.02, "FEED CCW vs CW shifter/comb routing differs");
        }
    }

    // 9. Cascading modulation moves targets across all 4 ModNorm modes
    {
        Engine e0(7, false), e1(7, false);
        Params p;
        p.algorithm = 2; p.drone = true; p.attackSec = 0.005f;
        p.lfoRateHz = 4.0f; p.lfoDepth = 0.9f; p.envDepth = 0.9f;
        e0.setParams(p);
        p.atten[0] = 0.9f; p.atten[1] = 0.5f; p.atten[2] = 0.8f;
        e1.setParams(p);
        std::vector<float> L0, R0, L1, R1;
        renderSynth(e0, 24000, L0, R0);
        renderSynth(e1, 24000, L1, R1);
        double diff = 0.0;
        for (int i = 4800; i < 24000; ++i) diff += std::fabs(L0[i] - L1[i]);
        diff /= 19200.0;
        check(diff > 0.03, "cascading modulation attenuverters animate sound");
    }

    // 10. AetherHost multi-rate (44.1/48/96 kHz) zero-underrun + tempo Sync + CC 123 All Notes Off
    for (double rate : { 44100.0, 48000.0, 96000.0 }) {
        AetherHost synth(voiceById("aether"), 13);
        synth.setSampleRate(rate);
        synth.setTempo(132.0);
        synth.setParam(uint32_t(paramIdx(synth.def(), "sync")), 1.f);
        synth.setParam(uint32_t(paramIdx(synth.def(), "release")), 10.f);
        synth.noteOn(0, 60, 110);
        const uint32_t blk = 256;
        std::vector<float> oL(blk), oR(blk);
        float maxHeld = 0.f, maxTail = 0.f;
        const int blocks = int(rate * 2.0 / blk);
        for (int b = 0; b < blocks; ++b) {
            if (b == blocks / 3) synth.controlChange(0, 123, 0); // All Notes Off
            synth.process(oL.data(), oR.data(), blk);
            for (uint32_t i = 0; i < blk; ++i) {
                if (b == blocks / 4) maxHeld = std::max(maxHeld, std::fabs(oL[i]));
                if (b == blocks - 1) maxTail = std::max(maxTail, std::fabs(oL[i]));
            }
        }
        char label[64];
        std::snprintf(label, sizeof label, "AetherHost %.0f Hz: 0 underruns + CC 123", rate);
        check(synth.underruns() == 0 && maxHeld > 0.02f && maxTail < 0.02f, label);
    }

    // 11. Bank 2 extreme stress + mid-stream sweep across all 16 algorithms (pitch/morph/warp/span)
    {
        Engine e(77, false);
        Params p;
        p.drone = true;
        p.attackSec = 0.005f;
        p.feed = 0.85f;
        p.mix = 0.55f;
        float maxPk = 0.f;
        bool finite = true;
        float bL[kMaxBlock], bR[kMaxBlock];
        for (int a = 0; a < kNumAlgos; ++a) {
            p.algorithm = a;
            for (int st = 0; st < 4; ++st) {
                p.basisSemi = (st == 0) ? -36.f : (st == 1 ? 0.f : (st == 2 ? 24.f : 36.f));
                p.morph = (st & 1) ? 1.0f : 0.0f;
                p.scan = (st & 2) ? 1.0f : 0.0f;
                p.warp = (st & 1) ? 1.0f : -1.0f;
                p.span = (st & 2) ? 1.0f : -1.0f;
                e.setParams(p);
                for (int b = 0; b < 150; ++b) {
                    e.render(nullptr, nullptr, bL, bR, kMaxBlock);
                    for (int i = 0; i < kMaxBlock; ++i) {
                        if (!std::isfinite(bL[i]) || !std::isfinite(bR[i])) finite = false;
                        maxPk = std::max(maxPk, std::max(std::fabs(bL[i]), std::fabs(bR[i])));
                    }
                }
            }
        }
        char det[64];
        std::snprintf(det, sizeof det, "%d algos extreme corners peak=%.3f", kNumAlgos, maxPk);
        check(finite && maxPk <= 1.05f, "all algos extreme pitch/param sweep stability", det);
    }

    // 12. ShiftRegUnit (Free vs Clocked, Slew smoothing, anti-lockup)
    {
        ShiftRegUnit rCrisp, rSlew, rClk;
        rCrisp.reset(19); rSlew.reset(19); rClk.reset(19);
        float maxDeltaCrisp = 0.f, maxDeltaSlew = 0.f;
        float prevC = 0.f, prevS = 0.f, minClk = 2.f, maxClk = -2.f;
        for (int b = 0; b < 3000; ++b) { // 2 seconds at 32-frame blocks
            rCrisp.stepBlock(6.f, false, 0.7f, 0.0f, kMaxBlock);
            rSlew.stepBlock(6.f, false, 0.7f, 0.9f, kMaxBlock);
            rClk.stepBlock(8.f, true, 0.6f, 0.0f, kMaxBlock);
            if (b > 20) {
                maxDeltaCrisp = std::max(maxDeltaCrisp, std::fabs(rCrisp.cv() - prevC));
                maxDeltaSlew = std::max(maxDeltaSlew, std::fabs(rSlew.cv() - prevS));
                minClk = std::min(minClk, rClk.cv());
                maxClk = std::max(maxClk, rClk.cv());
            }
            prevC = rCrisp.cv(); prevS = rSlew.cv();
        }
        char det[96];
        std::snprintf(det, sizeof det, "dCrisp=%.3f dSlew=%.3f clkSpan=%.2f", maxDeltaCrisp, maxDeltaSlew, maxClk - minClk);
        check(maxDeltaCrisp > 0.1f && maxDeltaSlew < maxDeltaCrisp * 0.45f && (maxClk - minClk) > 0.4f,
              "ShiftReg Free/Clocked steps + Slew smoothing", det);
    }

    // 13. AttractorUnit (X/Y/Z non-repeating bounded chaos + Balance well skew)
    {
        AttractorUnit sNeg, sPos;
        sNeg.reset(7); sPos.reset(7);
        double sumNeg = 0.0, sumPos = 0.0;
        float minX = 2.f, maxX = -2.f;
        bool okFinite = true;
        for (int b = 0; b < 15000; ++b) { // 10 seconds Fast Attractor
            sNeg.stepBlock(AttrSpeed::Fast, -0.85f, kMaxBlock);
            sPos.stepBlock(AttrSpeed::Fast, +0.85f, kMaxBlock);
            if (!std::isfinite(sPos.x()) || !std::isfinite(sPos.y()) || !std::isfinite(sPos.z())) okFinite = false;
            sumNeg += sNeg.x();
            sumPos += sPos.x();
            minX = std::min(minX, sPos.x());
            maxX = std::max(maxX, sPos.x());
        }
        char det[96];
        std::snprintf(det, sizeof det, "meanNeg=%.3f meanPos=%.3f span=%.2f", sumNeg / 15000.0, sumPos / 15000.0, maxX - minX);
        check(okFinite && (sumPos - sumNeg) > 500.0 && (maxX - minX) > 0.2f,
              "Attractor double-scroll chaos + Balance skew", det);
    }

    // 14. WanderUnit (Step/Smooth/Jitter + step clustering)
    {
        WanderUnit wTight, wWide;
        wTight.reset(31); wWide.reset(31);
        double stepVarTight = 0.0, stepVarWide = 0.0, jitDiff = 0.0;
        float pT = wTight.stepped(), pW = wWide.stepped();
        for (int b = 0; b < 4500; ++b) { // 3 seconds
            wTight.stepBlock(6.f, 0.05f, 0.45f, kMaxBlock);
            wWide.stepBlock(6.f, 0.98f, 0.45f, kMaxBlock);
            stepVarTight += std::fabs(wTight.stepped() - pT);
            stepVarWide += std::fabs(wWide.stepped() - pW);
            jitDiff += std::fabs(wWide.jitter() - wWide.smooth());
            pT = wTight.stepped(); pW = wWide.stepped();
        }
        char det[96];
        std::snprintf(det, sizeof det, "jumpTight=%.2f jumpWide=%.2f jitVsSmooth=%.2f", stepVarTight, stepVarWide, jitDiff / 4500.0);
        check(stepVarWide > stepVarTight * 1.3f && (jitDiff / 4500.0) > 0.03,
              "Wander Step/Smooth/Jitter + step clustering", det);
    }

    // 15. 4-Slot Routing Matrix (bypass, Amt + Offset, cross-modulation + Shift-Reg Clocked/Unclocked)
    {
        Engine eOff(5, false), eMat(5, false);
        Params p;
        p.algorithm = 20; // Shift-Reg Chaos
        p.drone = true; p.attackSec = 0.005f;
        p.rngClocked = true; p.tempoBpm = 128.f; p.rngRateHz = 8.f; p.rngChaos = 0.65f;
        p.wndRateHz = 5.f; p.attrSpeed = AttrSpeed::Fast;
        eOff.setParams(p);

        p.matrix[0] = { uint8_t(ModSrc::ShiftReg), uint8_t(ModDst::Field), 0.7f, 0.25f };
        p.matrix[1] = { uint8_t(ModSrc::WndJitter), uint8_t(ModDst::Morph), 0.6f, 0.1f };
        p.matrix[2] = { uint8_t(ModSrc::AttrX), uint8_t(ModDst::ShiftRate), 0.5f, 0.f };
        p.matrix[3] = { uint8_t(ModSrc::Off), uint8_t(ModDst::Basis), 0.f, 0.4f }; // pure Offset bias
        eMat.setParams(p);

        std::vector<float> L0, R0, L1, R1;
        renderSynth(eOff, 24000, L0, R0);
        renderSynth(eMat, 24000, L1, R1);
        double diff = 0.0;
        for (int i = 4800; i < 24000; ++i) diff += std::fabs(L0[i] - L1[i]);
        diff /= 19200.0;
        char det[64];
        std::snprintf(det, sizeof det, "meanDiff=%.4f peak=%.3f", diff, peakOf(L1));
        check(allFinite(L1) && diff > 0.03 && peakOf(L1) <= 1.05f,
              "4-slot Matrix (Src/Dst/Amt/Off + cross-mod)", det);
    }

    // 16. BBD Taps (Synth override + FX parallel CW vs ping-pong CCW + extra Level/LFO/Shimmer destinations)
    {
        // Aether FX BBD Taps: parallel vs ping-pong stereo echo verification
        const int N = 48000;
        std::vector<float> inL(N, 0.f), inR(N, 0.f), pL, pR, ppL, ppR;
        for (int i = 0; i < 4800; ++i) {
            inL[i] = 0.65f * std::sin(kTwoPi * 330.f * float(i) / kRateF);
            inR[i] = 0.15f * std::sin(kTwoPi * 330.f * float(i) / kRateF);
        }
        Engine ePar(11, true), ePp(11, true);
        Params p;
        p.isFx = true; p.fxProcMode = ProcMode::BbdTaps; p.mix = 1.f;
        p.timeSec = 0.12f; p.form = 0.65f; p.seed = 20;
        p.feed = +0.65f; ePar.setParams(p); renderFx(ePar, inL, inR, pL, pR);
        p.feed = -0.65f; ePp.setParams(p);  renderFx(ePp, inL, inR, ppL, ppR);
        const float tailPar = rmsOf(pL, 8000, 36000);
        const float tailPpR = rmsOf(ppR, 8000, 36000);
        double diffPp = 0.0;
        for (int i = 8000; i < 36000; ++i) diffPp += std::fabs(pR[i] - ppR[i]);
        diffPp /= 28000.0;
        char det[96];
        std::snprintf(det, sizeof det, "par=%.3f ppR=%.3f diff=%.4f peak=%.3f",
                      tailPar, tailPpR, diffPp, std::max(peakOf(pL), peakOf(ppR)));
        check(allFinite(pL) && allFinite(ppR) && tailPar > 0.03f && tailPpR > 0.03f && diffPp > 0.02,
              "BBD Taps parallel (CW) vs ping-pong (CCW)", det);

        // Synth procMode override (BBD Taps) + Level / LfoRate / ShmDecay / ShmTone destinations
        Engine eS(17, false);
        Params ps;
        ps.algorithm = 21; // Dual Drone (default Chamber) overridden to BBD Taps
        ps.procMode = 3;   // BBD Taps
        ps.drone = true; ps.attackSec = 0.005f; ps.mix = 0.55f; ps.feed = -0.6f;
        ps.shimmerOn = true; ps.shimmerMix = 0.45f;
        ps.matrix[0] = { uint8_t(ModSrc::ShiftGate), uint8_t(ModDst::Level), 0.5f, 0.1f };
        ps.matrix[1] = { uint8_t(ModSrc::AttrX), uint8_t(ModDst::LfoRate), 0.6f, 0.f };
        ps.matrix[2] = { uint8_t(ModSrc::WndSmooth), uint8_t(ModDst::ShmDecay), 0.5f, 0.f };
        ps.matrix[3] = { uint8_t(ModSrc::Lfo), uint8_t(ModDst::ShmTone), 0.6f, 0.f };
        eS.setParams(ps);
        std::vector<float> sL, sR;
        renderSynth(eS, 24000, sL, sR);
        check(allFinite(sL) && allFinite(sR) && rmsOf(sL, 4800) > 0.03f && peakOf(sL) <= 1.05f,
              "Synth procMode=BBD Taps + Level/LFO/Shm destinations");
    }

    // 17. Modulator On/Off switches (LFO, Shift Reg, Attractor, Wander): Off zeroes modulation cleanly
    {
        auto maxDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
            float m = 0.f;
            for (size_t i = 0; i < a.size(); ++i) m = std::max(m, std::fabs(a[i] - b[i]));
            return m;
        };

        // Baseline: zero modulation
        Params base;
        base.algorithm = 0; base.drone = true; base.attackSec = 0.005f; base.mix = 0.f;
        base.lfoDepth = 0.f; base.envDepth = 0.f; base.atDepth = 0.f;
        std::vector<float> bL, bR;
        {
            Engine e(31, false);
            e.setParams(base);
            renderSynth(e, 12000, bL, bR);
        }

        // LFO Off silences both quick AllLfo and Matrix ModSrc::Lfo
        {
            Params pOn = base, pOff = base;
            pOn.modNorm = pOff.modNorm = ModNorm::AllLfo;
            pOn.lfoRateHz = pOff.lfoRateHz = 6.f;
            pOn.lfoDepth = pOff.lfoDepth = 1.f;
            pOn.atten[0] = pOff.atten[0] = 0.9f;
            pOn.matrix[0] = pOff.matrix[0] = { uint8_t(ModSrc::Lfo), uint8_t(ModDst::Basis), 0.8f, 0.f };
            pOn.lfoOn = true;
            pOff.lfoOn = false;
            std::vector<float> onL, onR, offL, offR;
            Engine eOn(31, false), eOff(31, false);
            eOn.setParams(pOn);  renderSynth(eOn, 12000, onL, onR);
            eOff.setParams(pOff); renderSynth(eOff, 12000, offL, offR);
            const float dOn = maxDiff(bL, onL), dOff = maxDiff(bL, offL);
            char det[64];
            std::snprintf(det, sizeof det, "onDiff=%.4f offDiff=%.6f", dOn, dOff);
            check(dOn > 0.05f && dOff < 1e-6f, "Modulator switch: lfo_on=Off silences LFO", det);
        }

        // Shift Reg / Attractor / Wander Off silence both quick ModNorm and Matrix routes
        struct Case { const char* name; ModNorm norm; ModSrc src; int which; };
        const Case cases[3] = {
            { "Modulator switch: rng_on=Off silences Shift Reg",   ModNorm::AllShift,   ModSrc::ShiftReg,  0 },
            { "Modulator switch: sloth_on=Off silences Attractor", ModNorm::AllAttract, ModSrc::AttrX,     1 },
            { "Modulator switch: wog_on=Off silences Wander",      ModNorm::AllWander,  ModSrc::WndJitter, 2 },
        };
        for (const auto& c : cases) {
            Params pOn = base, pOff = base;
            pOn.modNorm = pOff.modNorm = c.norm;
            pOn.atten[0] = pOff.atten[0] = 0.9f;
            pOn.rngRateHz = pOff.rngRateHz = 12.f;
            pOn.attrSpeed = pOff.attrSpeed = AttrSpeed::Fast;
            pOn.wndRateHz = pOff.wndRateHz = 10.f;
            pOn.matrix[0] = pOff.matrix[0] = { uint8_t(c.src), uint8_t(ModDst::Basis), 0.8f, 0.f };
            if (c.which == 0) pOff.rngOn = false;
            if (c.which == 1) pOff.attrOn = false;
            if (c.which == 2) pOff.wndOn = false;
            std::vector<float> onL, onR, offL, offR;
            Engine eOn(31, false), eOff(31, false);
            eOn.setParams(pOn);   renderSynth(eOn, 12000, onL, onR);
            eOff.setParams(pOff); renderSynth(eOff, 12000, offL, offR);
            const float dOn = maxDiff(bL, onL), dOff = maxDiff(bL, offL);
            char det[64];
            std::snprintf(det, sizeof det, "onDiff=%.4f offDiff=%.6f", dOn, dOff);
            check(dOn > 0.05f && dOff < 1e-6f, c.name, det);
        }

        // Host wiring & defaults
        {
            const VoiceDef& vd = voiceById("aether");
            AetherHost h(vd, 1);
            auto ep0 = h.engineParams();
            const bool defsOn = ep0.lfoOn && ep0.rngOn && ep0.attrOn && ep0.wndOn;
            h.setParam(uint32_t(paramIdx(vd, "lfo_on")), 0.f);
            h.setParam(uint32_t(paramIdx(vd, "rng_on")), 0.f);
            h.setParam(uint32_t(paramIdx(vd, "sloth_on")), 0.f);
            h.setParam(uint32_t(paramIdx(vd, "wog_on")), 0.f);
            auto ep1 = h.engineParams();
            const bool allOff = !ep1.lfoOn && !ep1.rngOn && !ep1.attrOn && !ep1.wndOn;
            const VoiceDef& fvd = voiceById("aether_fx");
            AetherHost fh(fvd, 1);
            const bool fxDefOn = fh.engineParams().lfoOn;
            fh.setParam(uint32_t(paramIdx(fvd, "lfo_on")), 0.f);
            const bool fxOff = !fh.engineParams().lfoOn;
            check(defsOn && allOff && fxDefOn && fxOff,
                  "Host wiring: lfo_on/rng_on/sloth_on/wog_on defaults & toggles");
        }
    }

    std::printf("aether_test: %s\n", gFail ? "FAILED" : "PASSED");
    return gFail ? 1 : 0;
}
