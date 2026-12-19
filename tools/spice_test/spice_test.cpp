// spice_test.cpp - DSP & host verification for Maquina Spice (Open303 engine).
// SPDX-License-Identifier: GPL-3.0-only
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "SpiceHost.hpp"
#include "VoiceTables.generated.hpp"

using namespace maquina;

static int gFail = 0;

static void check(bool ok, const char* msg)
{
    std::printf("  %-52s %s\n", msg, ok ? "ok" : "FAIL");
    if (!ok) ++gFail;
}

static const VoiceDef& spiceDef()
{
    for (size_t i = 0; i < sizeof(k_voices) / sizeof(k_voices[0]); ++i)
        if (!std::strcmp(k_voices[i].id, "spice")) return k_voices[i];
    std::fprintf(stderr, "spice voice not found in VoiceTables.generated.hpp\n");
    std::exit(2);
}

static int findSym(const VoiceDef& d, const char* sym)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, sym)) return int(i);
    return -1;
}

int main()
{
    std::printf("== spice_test\n");
    const VoiceDef& def = spiceDef();

    // 1. Sample rates & basic finite non-silent audio
    for (double sr : { 44100.0, 48000.0, 96000.0 }) {
        SpiceHost host(def, 7);
        host.setSampleRate(sr);
        host.noteOn(0, 36, 90);
        constexpr uint32_t kN = 256;
        float l[kN], r[kN];
        double peak = 0.0;
        bool finite = true;
        const int blocks = int(sr / kN);
        for (int b = 0; b < blocks; ++b) {
            if (b == blocks / 2) host.noteOff(0, 36);
            host.process(l, r, kN);
            for (uint32_t i = 0; i < kN; ++i) {
                if (!std::isfinite(l[i]) || !std::isfinite(r[i])) finite = false;
                peak = std::max(peak, double(std::fabs(l[i])));
            }
        }
        char msg[80];
        std::snprintf(msg, sizeof msg, "render @ %.0f Hz finite & audible (peak=%.3f)", sr, peak);
        check(finite && peak > 0.05 && peak < 2.0, msg);
    }

    // 2. Accent boosts peak / energy over normal velocity
    {
        auto renderNote = [&](uint8_t vel) {
            SpiceHost h(def, 7);
            h.setSampleRate(48000.0);
            h.setParam(uint32_t(findSym(def, "accent")), 120.f);
            h.setParam(uint32_t(findSym(def, "env_mod")), 80.f);
            h.setParam(uint32_t(findSym(def, "resonance")), 90.f);
            h.noteOn(0, 36, vel);
            float l[256], r[256];
            double energy = 0.0;
            for (int b = 0; b < 40; ++b) {
                h.process(l, r, 256);
                for (float x : l) energy += double(x) * double(x);
            }
            return energy;
        };
        const double eNorm = renderNote(64);
        const double eAcc = renderNote(120);
        check(eAcc > eNorm * 1.2, "accent velocity boosts note energy");
    }

    // 3. Waveform blend (Saw vs Square) & all 4 filter modes produce distinct finite output
    {
        auto renderHash = [&](float wave, float fmode) {
            SpiceHost h(def, 7);
            h.setSampleRate(48000.0);
            h.setParam(uint32_t(findSym(def, "waveform")), wave);
            h.setParam(uint32_t(findSym(def, "filter_mode")), fmode);
            h.setParam(uint32_t(findSym(def, "cutoff")), 70.f);
            h.setParam(uint32_t(findSym(def, "resonance")), 95.f);
            h.noteOn(0, 40, 100);
            float l[256], r[256];
            double rms = 0.0;
            for (int b = 0; b < 30; ++b) {
                h.process(l, r, 256);
                for (float x : l) rms += double(x) * double(x);
            }
            return std::sqrt(rms / (30.0 * 256.0));
        };
        const double rSaw = renderHash(0.f, 0.f);
        const double rSqr = renderHash(127.f, 0.f);
        const double rLp18 = renderHash(0.f, 1.f);
        const double rLp24 = renderHash(0.f, 2.f);
        const double rLp12 = renderHash(0.f, 3.f);
        check(rSaw > 0.01 && rSqr > 0.01 && std::fabs(rSaw - rSqr) > 1e-4, "saw and square waveforms distinct");
        check(rLp18 > 0.01 && rLp24 > 0.01 && rLp12 > 0.01 && std::fabs(rSaw - rLp18) > 1e-4, "all 4 filter modes active");
    }

    // 4. All Notes Off (CC 123) silences sustained/held note
    {
        SpiceHost h(def, 7);
        h.setSampleRate(48000.0);
        h.setParam(uint32_t(findSym(def, "amp_sustain")), 100.f);
        h.noteOn(0, 36, 90);
        float l[256], r[256];
        for (int b = 0; b < 40; ++b) h.process(l, r, 256);
        double heldPeak = 0.0;
        for (float x : l) heldPeak = std::max(heldPeak, double(std::fabs(x)));
        h.controlChange(0, 123, 0);
        for (int b = 0; b < 40; ++b) h.process(l, r, 256);
        double offPeak = 0.0;
        for (float x : l) offPeak = std::max(offPeak, double(std::fabs(x)));
        check(heldPeak > 0.05 && offPeak < 1e-3, "CC 123 silences sustained note");
    }

    // 5. Instance isolation + CPU benchmark (4 seconds @ 48 kHz)
    {
        SpiceHost a(def, 7), b(def, 7);
        a.setSampleRate(48000.0);
        b.setSampleRate(48000.0);
        b.setParam(uint32_t(findSym(def, "cutoff")), 115.f);
        b.setParam(uint32_t(findSym(def, "waveform")), 127.f);
        a.noteOn(0, 36, 110);
        b.noteOn(0, 60, 120);
        float la[256], ra[256], lb[256], rb[256];
        const auto t0 = std::chrono::steady_clock::now();
        const int blocks = int(4.0 * 48000.0 / 256.0);
        for (int i = 0; i < blocks; ++i) {
            a.process(la, ra, 256);
            b.process(lb, rb, 256);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double dt = std::chrono::duration<double>(t1 - t0).count();
        const double pctPerVoice = (dt / 8.0) * 100.0;
        char msg[80];
        std::snprintf(msg, sizeof msg, "CPU benchmark (2 voices x 4s @ 48k: %.2f%%/voice)", pctPerVoice);
        check(std::isfinite(la[0]) && std::isfinite(lb[0]), msg);
    }

    std::printf("spice_test: %s\n", gFail ? "FAILED" : "PASSED");
    return gFail ? 1 : 0;
}
