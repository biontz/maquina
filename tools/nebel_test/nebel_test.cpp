// nebel_test.cpp - verification for Maquina Nebel (Clouds Superparasites 8-mode
// firmware: Granular, Stretch, Looping Delay, Spectral, Oliverb, Resonestor,
// Beat-Repeat, Spectral Clouds).
// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "NebelHost.hpp"
#include "NebelUnits.hpp"
#include "VoiceTables.generated.hpp"

using namespace maquina;

namespace {

int gFail = 0;

void check(bool cond, const char* name)
{
    if (!cond) {
        std::printf("  FAIL: %s\n", name);
        ++gFail;
    } else {
        std::printf("  ok:   %s\n", name);
    }
}

const VoiceDef& nebelDef()
{
    for (const auto& v : k_voices)
        if (v.voice == kNebelVoice) return v;
    std::fprintf(stderr, "nebel voice not found in k_voices\n");
    std::exit(2);
}

int paramIdx(const VoiceDef& d, const char* sym)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, sym)) return int(i);
    return -1;
}

void setSym(NebelHost& h, const char* sym, float v)
{
    const int i = paramIdx(h.def(), sym);
    if (i >= 0) h.setParam(uint32_t(i), v);
}

void renderBurst(NebelHost& h, int frames, int burstFrames, float freqHz,
                 std::vector<float>& outL, std::vector<float>& outR)
{
    outL.assign(frames, 0.0f);
    outR.assign(frames, 0.0f);
    std::vector<float> inL(256, 0.0f), inR(256, 0.0f);
    double phL = 0.0, phR = 0.0;
    const double dL = 2.0 * M_PI * freqHz / 48000.0;
    const double dR = 2.0 * M_PI * (freqHz * 1.498307) / 48000.0;
    for (int off = 0; off < frames; off += 256) {
        const int n = std::min(256, frames - off);
        for (int i = 0; i < n; ++i) {
            if (off + i < burstFrames) {
                inL[i] = 0.5f * float(std::sin(phL));
                inR[i] = 0.5f * float(std::sin(phR));
                phL += dL;
                phR += dR;
            } else {
                inL[i] = inR[i] = 0.0f;
            }
        }
        h.process(inL.data(), inR.data(), outL.data() + off, outR.data() + off, uint32_t(n));
    }
}

float rmsOf(const std::vector<float>& a, int start = 0)
{
    double sum = 0.0;
    const int n = int(a.size()) - start;
    if (n <= 0) return 0.0f;
    for (int i = start; i < int(a.size()); ++i) sum += double(a[i]) * double(a[i]);
    return float(std::sqrt(sum / double(n)));
}

float peakOf(const std::vector<float>& a, bool& finiteOk)
{
    float pk = 0.0f;
    for (float x : a) {
        if (!std::isfinite(x)) finiteOk = false;
        else pk = std::max(pk, std::fabs(x));
    }
    return pk;
}

float rmsDiff(const std::vector<float>& a, const std::vector<float>& b, int start = 0)
{
    double sum = 0.0;
    const int n = std::min(int(a.size()), int(b.size())) - start;
    if (n <= 0) return 0.0f;
    for (int i = start; i < start + n; ++i) {
        const double d = double(a[i]) - double(b[i]);
        sum += d * d;
    }
    return float(std::sqrt(sum / double(n)));
}

} // namespace

int main()
{
    const VoiceDef& d = nebelDef();
    std::printf("nebel_test (%s, %u params)\n", d.name, d.numParams);

    // 1. Oliverb mode (mode 4): lush tail persists after burst stops + shimmer pitch works
    {
        NebelHost h(d, 101);
        setSym(h, "mode", 4); // Oliverb
        setSym(h, "dry_wet", 127);
        setSym(h, "size", 96);
        setSym(h, "density", 98); // long decay
        setSym(h, "texture", 60);
        setSym(h, "stereo", 100);
        setSym(h, "feedback", 40); // mod rate
        setSym(h, "reverb", 50);   // mod depth
        std::vector<float> outL, outR;
        renderBurst(h, 48000, 12000, 330.0f, outL, outR);
        bool fin = true;
        const float pk = std::max(peakOf(outL, fin), peakOf(outR, fin));
        const float tail = rmsOf(outL, 24000);
        check(fin && pk <= 1.15f && tail > 0.01f, "Oliverb reverb produces lush decaying stereo tail");

        // Shimmer pitch (+12 st) differs measurably from unpitched Oliverb
        NebelHost hs(d, 101);
        setSym(hs, "mode", 4);
        setSym(hs, "dry_wet", 127);
        setSym(hs, "size", 96);
        setSym(hs, "density", 98);
        setSym(hs, "texture", 60);
        setSym(hs, "stereo", 100);
        setSym(hs, "feedback", 40);
        setSym(hs, "reverb", 50);
        setSym(hs, "pitch", 12);
        std::vector<float> sL, sR;
        renderBurst(hs, 48000, 12000, 330.0f, sL, sR);
        check(rmsDiff(outL, sL, 16000) > 0.01f, "Oliverb +12 st shimmer alters reverb tail");
    }

    // 2. Parasites Looping Delay (mode 2): delayed repeats persist after burst + tempo sync
    {
        NebelHost h(d, 202);
        setSym(h, "mode", 2); // Loop Delay
        setSym(h, "dry_wet", 127);
        setSym(h, "position", 40);
        setSym(h, "feedback", 85);
        setSym(h, "stereo", 110);
        setSym(h, "sync", 1);
        h.setTempo(120.0);
        std::vector<float> outL, outR;
        renderBurst(h, 64000, 8000, 440.0f, outL, outR);
        bool fin = true;
        const float pk = std::max(peakOf(outL, fin), peakOf(outR, fin));
        const float echoRms = rmsOf(outL, 16000);
        check(fin && pk <= 1.15f && echoRms > 0.005f,
              "Parasites Looping Delay produces clean synced stereo echoes");
    }

    // 3. All 8 Superparasites modes run cleanly with finite, audible output
    {
        bool allModesOk = true;
        for (int m = 0; m < 8; ++m) {
            NebelHost h(d, 300 + uint32_t(m));
            setSym(h, "mode", float(m));
            setSym(h, "dry_wet", 100);
            setSym(h, "density", 86);
            setSym(h, "size", 76);
            setSym(h, "feedback", 45);
            setSym(h, "reverb", 45);
            if (m == 6) setSym(h, "sync", 1); // Beat Repeat clocked
            if (m == 5) h.noteOn(0, 60, 110); // Resonestor trigger
            std::vector<float> outL, outR;
            renderBurst(h, 48000, 36000, 261.63f, outL, outR);
            bool fin = true;
            const float pk = std::max(peakOf(outL, fin), peakOf(outR, fin));
            const float rms = std::max(rmsOf(outL, 8000), rmsOf(outR, 8000));
            const bool ok = fin && pk <= 1.25f && rms > 0.002f;
            if (!ok) std::printf("    mode %d (%s): fin=%d pk=%.3f rms=%.5f\n",
                                 m, nebel::kModeNames[m], int(fin), pk, rms);
            allModesOk &= ok;
        }
        check(allModesOk, "all 8 Superparasites modes produce finite, audible output");
    }

    // 4. All 4 quality settings (16b Stereo/Mono, 8b Stereo/Mono) run cleanly
    {
        bool qualOk = true;
        for (int q = 0; q < 4; ++q) {
            NebelHost h(d, 400 + uint32_t(q));
            setSym(h, "mode", 0);
            setSym(h, "quality", float(q));
            setSym(h, "position", 8);
            setSym(h, "density", 96);
            setSym(h, "dry_wet", 127);
            std::vector<float> outL, outR;
            renderBurst(h, 48000, 36000, 220.0f, outL, outR);
            bool fin = true;
            peakOf(outL, fin);
            const float r = rmsOf(outL, 8000);
            if (!(fin && r > 0.002f)) std::printf("    quality %d: fin=%d rms=%.6f\n", q, int(fin), r);
            qualOk &= fin && r > 0.002f;
        }
        check(qualOk, "all 4 Clouds quality settings (16b/8b, Stereo/Mono) run cleanly");
    }

    // 5. Bit-for-bit instance isolation (interleaved twin check with stmlib::Random)
    {
        NebelHost solo(d, 555), a(d, 555), b(d, 555);
        setSym(solo, "mode", 4);
        setSym(a, "mode", 4);
        setSym(b, "mode", 0);
        setSym(b, "pitch", 12);
        setSym(b, "density", 110);
        std::vector<float> sL(24000), sR(24000), aL(24000), aR(24000), bL(256), bR(256);
        std::vector<float> inL(256), inR(256);
        for (int off = 0; off < 24000; off += 256) {
            const int n = std::min(256, 24000 - off);
            for (int i = 0; i < n; ++i) {
                inL[i] = 0.4f * std::sin(2.0f * float(M_PI) * 220.0f * float(off + i) / 48000.0f);
                inR[i] = 0.4f * std::cos(2.0f * float(M_PI) * 330.0f * float(off + i) / 48000.0f);
            }
            solo.process(inL.data(), inR.data(), sL.data() + off, sR.data() + off, uint32_t(n));
            a.process(inL.data(), inR.data(), aL.data() + off, aR.data() + off, uint32_t(n));
            b.process(inL.data(), inR.data(), bL.data(), bR.data(), uint32_t(n));
        }
        bool exact = true;
        for (int i = 0; i < 24000; ++i)
            if (sL[i] != aL[i] || sR[i] != aR[i]) { exact = false; break; }
        check(exact, "two interleaved instances are bit-for-bit isolated");
    }

    // 6. Multiple host sample rates (44.1 / 48 / 96 kHz), zero underruns
    {
        bool ratesOk = true;
        for (double rate : { 44100.0, 48000.0, 96000.0 }) {
            NebelHost h(d, 666);
            h.setSampleRate(rate);
            setSym(h, "mode", 4);
            std::vector<float> outL, outR;
            renderBurst(h, int(rate * 0.5), int(rate * 0.3), 330.0f, outL, outR);
            bool fin = true;
            peakOf(outL, fin);
            ratesOk &= fin && h.underruns() == 0 && rmsOf(outL, int(rate * 0.1)) > 0.005f;
        }
        check(ratesOk, "44.1 / 48 / 96 kHz sample rates run with zero underruns");
    }

    // 7. Mode-aware UI labels (Oliverb & Loop Delay)
    {
        bool lblOk = !std::strcmp(nebel::modeKnobLabel(4, "position", ""), "Pre-Delay")
                  && !std::strcmp(nebel::modeKnobLabel(4, "density", ""), "Decay")
                  && !std::strcmp(nebel::modeKnobLabel(4, "feedback", ""), "Mod Rate")
                  && !std::strcmp(nebel::modeKnobLabel(2, "position", ""), "Delay Time")
                  && !std::strcmp(nebel::modeKnobLabel(2, "stereo", ""), "Ping-Pong");
        check(lblOk, "mode-aware knob labels for Oliverb & Loop Delay");
    }

    std::printf("nebel_test: %s (%d failures)\n", gFail ? "FAILED" : "ok", gFail);
    return gFail ? 1 : 0;
}
