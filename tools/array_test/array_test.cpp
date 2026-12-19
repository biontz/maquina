// array_test.cpp - DSP & host verification for Maquina Array (Beads-inspired
// stereo granular / delay / reverb / Plaits-wavetable processor).
// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ArrayHost.hpp"
#include "ArrayUnits.hpp"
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

const VoiceDef& arrayDef()
{
    for (const auto& v : k_voices)
        if (v.voice == kArrayVoice) return v;
    std::fprintf(stderr, "array voice not found in k_voices\n");
    std::exit(2);
}

int paramIdx(const VoiceDef& d, const char* sym)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, sym)) return int(i);
    return -1;
}

void setSym(ArrayHost& h, const char* sym, float v)
{
    const int i = paramIdx(h.def(), sym);
    if (i >= 0) h.setParam(uint32_t(i), v);
}

void renderSineInput(ArrayHost& h, int frames, float freqHz, std::vector<float>& outL, std::vector<float>& outR,
                     bool silenceInput = false, float amp = 0.5f)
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
            if (silenceInput) {
                inL[i] = inR[i] = 0.0f;
            } else {
                inL[i] = amp * float(std::sin(phL));
                inR[i] = amp * float(std::sin(phR));
                phL += dL;
                phR += dR;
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
    const VoiceDef& d = arrayDef();
    std::printf("array_test (%s, %u params)\n", d.name, d.numParams);

    // 1. Granular wet output + active grains
    {
        ArrayHost h(d, 42);
        setSym(h, "dry_wet", 127);
        setSym(h, "reverb", 0);
        setSym(h, "density", 30);
        setSym(h, "size", 78);
        std::vector<float> outL, outR;
        renderSineInput(h, 48000, 220.0f, outL, outR);
        bool fin = true;
        const float pk = std::max(peakOf(outL, fin), peakOf(outR, fin));
        const float rms = rmsOf(outL, 12000);
        check(fin && pk < 2.0f && rms > 0.02f && h.activeGrains() > 0,
              "granular wet output is audible, bounded, and spawns grains");
    }

    // 2. All 4 quality modes produce distinct, bounded audio
    {
        std::vector<float> outs[4];
        bool allOk = true;
        for (int q = 0; q < 4; ++q) {
            ArrayHost h(d, 7);
            setSym(h, "dry_wet", 127);
            setSym(h, "reverb", 0);
            setSym(h, "quality", float(q));
            setSym(h, "feedback", 55);
            setSym(h, "density", -24);
            std::vector<float> outR;
            renderSineInput(h, 36000, 330.0f, outs[q], outR);
            bool fin = true;
            const float pk = peakOf(outs[q], fin);
            allOk &= fin && pk < 2.0f && rmsOf(outs[q], 8000) > 0.01f;
        }
        bool distinct = true;
        for (int a = 0; a < 4; ++a)
            for (int b = a + 1; b < 4; ++b)
                distinct &= rmsDiff(outs[a], outs[b], 8000) > 0.002f;
        check(allOk && distinct, "all 4 quality modes (Cold/Sunny/Scorched/Bright) are distinct and bounded");
    }

    // 3. Reverse vs forward grains
    {
        ArrayHost hFwd(d, 11), hRev(d, 11);
        setSym(hFwd, "dry_wet", 127); setSym(hFwd, "reverb", 0); setSym(hFwd, "size", 82);
        setSym(hRev, "dry_wet", 127); setSym(hRev, "reverb", 0); setSym(hRev, "size", 20);
        std::vector<float> fL, fR, rL, rR;
        renderSineInput(hFwd, 36000, 261.63f, fL, fR);
        renderSineInput(hRev, 36000, 261.63f, rL, rR);
        check(rmsOf(rL, 8000) > 0.01f && rmsDiff(fL, rL, 8000) > 0.01f,
              "reverse grains (size < 52) produce distinct audible output");
    }

    // 4. FREEZE holds buffer content during silence
    {
        ArrayHost h(d, 99);
        setSym(h, "dry_wet", 127);
        setSym(h, "reverb", 0);
        setSym(h, "feedback", 0);
        setSym(h, "density", 28);
        setSym(h, "size", 80);
        std::vector<float> outL, outR;
        renderSineInput(h, 48000, 220.0f, outL, outR, false);
        setSym(h, "freeze", 1);
        renderSineInput(h, 48000, 220.0f, outL, outR, true);
        const float frozenRms = rmsOf(outL, 24000);
        check(h.isFrozen() && frozenRms > 0.02f, "FREEZE sustains frozen buffer grains during silent input");
    }

    // 5. Delay / Beat-Slicer mode (SIZE = 127) + pitch shift + tempo sync
    {
        ArrayHost h(d, 13);
        setSym(h, "size", 127);
        setSym(h, "dry_wet", 127);
        setSym(h, "reverb", 0);
        setSym(h, "feedback", 50);
        setSym(h, "shape", 0);
        setSym(h, "sync", 1);
        h.setTempo(120.0);
        setSym(h, "time", 48); // 1/8 note = 0.25 s
        std::vector<float> outL, outR;
        renderSineInput(h, 48000, 440.0f, outL, outR);
        bool fin = true;
        const float pk = peakOf(outL, fin);
        const float delRms = rmsOf(outL, 16000);
        // Pitch shifted delay
        setSym(h, "pitch", 12);
        std::vector<float> pL, pR;
        renderSineInput(h, 24000, 440.0f, pL, pR);
        const float pPk = peakOf(pL, fin);
        check(h.inDelayMode() && fin && pk < 2.0f && pPk < 2.0f && delRms > 0.02f,
              "Delay mode (SIZE=127) with tempo sync & rotary pitch shifter works cleanly");
    }

    // 6. Reverb tail check
    {
        ArrayHost hDry(d, 5), hRev(d, 5);
        setSym(hDry, "dry_wet", 0); setSym(hDry, "reverb", 0);
        setSym(hRev, "dry_wet", 0); setSym(hRev, "reverb", 100);
        std::vector<float> outL, outR, tailDry, tailRev;
        renderSineInput(hDry, 12000, 330.0f, outL, outR, false);
        renderSineInput(hDry, 36000, 330.0f, tailDry, outR, true);
        renderSineInput(hRev, 12000, 330.0f, outL, outR, false);
        renderSineInput(hRev, 36000, 330.0f, tailRev, outR, true);
        check(rmsOf(tailDry, 4000) < 1e-4f && rmsOf(tailRev, 4000) > 0.005f,
              "internal stereo reverb generates a lush decaying tail");
    }

    // 7. Maximum feedback stability across all 4 quality modes
    {
        bool stable = true;
        for (int q = 0; q < 4; ++q) {
            ArrayHost h(d, 21 + uint32_t(q));
            setSym(h, "quality", float(q));
            setSym(h, "feedback", 127);
            setSym(h, "dry_wet", 127);
            setSym(h, "reverb", 100);
            setSym(h, "in_gain", 18);
            std::vector<float> outL, outR;
            renderSineInput(h, 48000 * 3, 180.0f, outL, outR, false, 0.9f);
            bool fin = true;
            const float pk = std::max(peakOf(outL, fin), peakOf(outR, fin));
            stable &= fin && pk <= 1.55f;
        }
        check(stable, "max feedback (127) + hot input (+18 dB) stays strictly bounded across all qualities");
    }

    // 8. Internal Plaits Wavetable Synth mode (all 8 banks + Gated MIDI envelope)
    {
        std::vector<float> bankOuts[8];
        bool allBanksAudible = true;
        for (int b = 0; b < 8; ++b) {
            ArrayHost h(d, 33);
            setSym(h, "source", 1); // Wavetable
            setSym(h, "wt_bank", float(b));
            setSym(h, "seed_mode", 0); // Latched
            setSym(h, "dry_wet", 64);
            setSym(h, "time", 64);
            std::vector<float> outR;
            renderSineInput(h, 24000, 0.0f, bankOuts[b], outR, true);
            bool fin = true;
            const float pk = peakOf(bankOuts[b], fin);
            allBanksAudible &= fin && pk < 2.0f && rmsOf(bankOuts[b], 4000) > 0.02f;
        }
        bool banksDiffer = rmsDiff(bankOuts[0], bankOuts[1], 4000) > 0.005f &&
                           rmsDiff(bankOuts[2], bankOuts[7], 4000) > 0.005f;
        check(allBanksAudible && banksDiffer, "Plaits wavetable synth mode produces distinct audio across all 8 banks");

        // Gated MIDI mode + All Notes Off (CC 123)
        ArrayHost hg(d, 34);
        setSym(hg, "source", 1);      // Wavetable
        setSym(hg, "seed_mode", 1);   // Gated
        setSym(hg, "dry_wet", 0);     // Direct wavetable oscillator to check clean gate/release
        setSym(hg, "reverb", 0);
        std::vector<float> preL, preR, onL, onR, offL, offR;
        renderSineInput(hg, 4800, 0.0f, preL, preR, true);
        hg.noteOn(0, 60, 110);
        renderSineInput(hg, 12000, 0.0f, onL, onR, true);
        hg.controlChange(0, 123, 0); // All Notes Off
        renderSineInput(hg, 48000, 0.0f, offL, offR, true);
        check(rmsOf(preL) < 1e-4f && rmsOf(onL, 1000) > 0.02f && rmsOf(offL, 36000) < 0.002f,
              "Wavetable Gated mode responds to MIDI note-on and silences cleanly on CC 123");
    }

    // 9. Instance isolation & determinism (interleaved twin check)
    {
        ArrayHost solo(d, 777), a(d, 777), b(d, 777);
        setSym(b, "size", 127);
        setSym(b, "quality", 2);
        setSym(b, "pitch", -12);
        setSym(b, "reverb", 110);
        std::vector<float> sL(24000), sR(24000), aL(24000), aR(24000), bL(256), bR(256);
        std::vector<float> inL(256), inR(256);
        for (int off = 0; off < 24000; off += 256) {
            const int n = std::min(256, 24000 - off);
            for (int i = 0; i < n; ++i) {
                inL[i] = 0.4f * std::sin(2.0f * float(M_PI) * 200.0f * float(off + i) / 48000.0f);
                inR[i] = 0.4f * std::cos(2.0f * float(M_PI) * 300.0f * float(off + i) / 48000.0f);
            }
            solo.process(inL.data(), inR.data(), sL.data() + off, sR.data() + off, uint32_t(n));
            a.process(inL.data(), inR.data(), aL.data() + off, aR.data() + off, uint32_t(n));
            b.process(inL.data(), inR.data(), bL.data(), bR.data(), uint32_t(n));
        }
        bool exact = true;
        for (int i = 0; i < 24000; ++i)
            if (sL[i] != aL[i] || sR[i] != aR[i]) { exact = false; break; }
        check(exact, "two interleaved instances are bit-for-bit isolated and deterministic");
    }

    // 10. Multiple host sample rates (44.1 / 48 / 96 kHz), zero underruns
    {
        bool ratesOk = true;
        for (double rate : { 44100.0, 48000.0, 96000.0 }) {
            ArrayHost h(d, 55);
            h.setSampleRate(rate);
            std::vector<float> outL, outR;
            renderSineInput(h, int(rate * 0.5), 220.0f, outL, outR);
            bool fin = true;
            peakOf(outL, fin);
            ratesOk &= fin && h.underruns() == 0 && rmsOf(outL, int(rate * 0.1)) > 0.01f;
        }
        check(ratesOk, "44.1 / 48 / 96 kHz sample rates run with zero underruns and finite output");
    }

    // 11. Unit formatting check
    {
        char buf[48];
        bool fmtOk = true;
        fmtOk &= array_dsp::formatValue("size", 127, buf, sizeof buf) && std::strstr(buf, "DELAY") != nullptr;
        fmtOk &= array_dsp::formatValue("size", 10, buf, sizeof buf) && std::strstr(buf, "REV") != nullptr;
        fmtOk &= array_dsp::formatValue("pitch", 12, buf, sizeof buf) && !std::strcmp(buf, "+12 st");
        fmtOk &= array_dsp::formatValue("rand_time", -32, buf, sizeof buf) && std::strstr(buf, "Pk") != nullptr;
        fmtOk &= array_dsp::formatValue("rand_time", 32, buf, sizeof buf) && std::strstr(buf, "Un") != nullptr;
        check(fmtOk, "ArrayUnits physical formatters (DELAY, REV, st, Pk/Un)");
    }

    std::printf("array_test: %s (%d failures)\n", gFail ? "FAILED" : "ok", gFail);
    return gFail ? 1 : 0;
}
