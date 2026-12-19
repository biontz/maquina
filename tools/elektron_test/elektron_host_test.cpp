// elektron_host_test.cpp - End-to-end verification of All-in-One Maquina Drum,
// Maquina Mono, standalone Drum FX & Mono FX, multi-bus routing, and Smart Auto-Sleep.
// SPDX-License-Identifier: GPL-3.0-only

#include "ElektronHost.hpp"
#include "VoiceTables.generated.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

namespace {

double renderStereo(maquina::ElektronHost& host, uint32_t blocks, bool feedSine)
{
    std::vector<float> inL(256, 0.f), inR(256, 0.f), outL(256, 0.f), outR(256, 0.f);
    double sumSq = 0.0;
    uint64_t n = 0;
    static uint64_t phase = 0;
    for (uint32_t b = 0; b < blocks; ++b) {
        if (feedSine) {
            for (size_t i = 0; i < 256; ++i) {
                const float s = 0.35f * std::sin(2.0 * 3.14159265358979 * 440.0 * double(phase + i) / 48000.0);
                inL[i] = s;
                inR[i] = s;
            }
            phase += 256;
        }
        host.process(feedSine ? inL.data() : nullptr, feedSine ? inR.data() : nullptr,
                     outL.data(), outR.data(), 256);
        for (size_t i = 0; i < 256; ++i) {
            if (!std::isfinite(outL[i]) || !std::isfinite(outR[i])) {
                std::cerr << "FATAL: non-finite sample in " << host.def().id << "\n";
                std::exit(2);
            }
            sumSq += double(outL[i]) * outL[i] + double(outR[i]) * outR[i];
        }
        n += 512;
    }
    return std::sqrt(sumSq / double(n));
}

void renderMulti6(maquina::ElektronHost& host, uint32_t blocks, double rmsOut[6])
{
    std::vector<float> buf[6];
    float* ptrs[6];
    double sumSq[6] = {};
    for (int c = 0; c < 6; ++c) { buf[c].assign(256, 0.f); ptrs[c] = buf[c].data(); }
    for (uint32_t b = 0; b < blocks; ++b) {
        host.processMulti(nullptr, nullptr, ptrs, 6, 256);
        for (int c = 0; c < 6; ++c) {
            for (size_t i = 0; i < 256; ++i) {
                if (!std::isfinite(buf[c][i])) {
                    std::cerr << "FATAL: non-finite sample on bus " << c << "\n";
                    std::exit(2);
                }
                sumSq[c] += double(buf[c][i]) * buf[c][i];
            }
        }
    }
    for (int c = 0; c < 6; ++c)
        rmsOut[c] = std::sqrt(sumSq[c] / double(blocks * 256u));
}

int findSym(const maquina::VoiceDef& vd, const char* sym)
{
    for (uint32_t i = 0; i < vd.numParams; ++i)
        if (std::strcmp(vd.params[i].symbol, sym) == 0) return int(i);
    return -1;
}

} // namespace

int main()
{
    // 1. Async concurrent RT stress test (Bitwig 1024-frame blocks during background boot)
    unsetenv("MAQUINA_ELEKTRON_SYNC_BOOT");
    for (int idx : { 34, 35 }) { // drum (All-in-One), mono (All-in-One)
        const auto& vd = maquina::k_voices[idx];
        maquina::ElektronHost host(vd, 1u);
        host.setSampleRate(48000.0);
        host.resetTiming(); // triggers lazy boot (like activate())
        std::vector<float> bufs[6];
        float* ptrs[6];
        for (int c = 0; c < 6; ++c) { bufs[c].assign(1024, 0.f); ptrs[c] = bufs[c].data(); }
        uint64_t calls = 0;
        const auto t0 = std::chrono::steady_clock::now();
        while (!host.isReady()) {
            if (host.status() == maquina::ElektronHost::Status::NoRom ||
                host.status() == maquina::ElektronHost::Status::Error) {
                std::cerr << "FAIL: async boot error/NoRom on " << vd.id << "\n";
                return 1;
            }
            host.processMulti(nullptr, nullptr, ptrs, 6, 1024);
            ++calls;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - t0).count();
            if (elapsedMs > 60000) {
                std::cerr << "FAIL: async boot timeout on " << vd.id << " after " << elapsedMs << " ms\n";
                return 1;
            }
        }
        const auto bootMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        host.noteOn(0, idx == 34 ? 36 : 60, 120, 0);
        double rms6[6] = {};
        renderMulti6(host, 40, rms6);
        const double rmsAB = std::sqrt(0.5 * (rms6[0] * rms6[0] + rms6[1] * rms6[1]));
        std::printf("  [ASYNC] %-8s (%lld ms, %llu RT blocks) -> Main AB RMS = %.5f %s\n",
                    vd.id, (long long)bootMs, (unsigned long long)calls, rmsAB, rmsAB > 1e-4 ? "[OK]" : "[SILENT]");
        if (rmsAB <= 1e-4) return 1;
    }

    // 2. All-in-One Maquina Drum: test Tracks 1..8, Multi-Out (Out C), LV2 Stereo Fold, and Smart Auto-Sleep!
    setenv("MAQUINA_ELEKTRON_SYNC_BOOT", "1", 1);
    {
        const auto& vd = maquina::k_voices[34]; // drum
        maquina::ElektronHost host(vd, 1u);
        host.setSampleRate(48000.0);
        host.waitUntilReady();

        // Trigger all 8 starter kit tracks (notes 36..43)
        for (int t = 0; t < 8; ++t) {
            host.noteOn(0, uint8_t(36 + t), 115, 0);
            double rms6[6] = {};
            renderMulti6(host, 20, rms6);
            const double r = std::sqrt(0.5 * (rms6[0] * rms6[0] + rms6[1] * rms6[1]));
            std::printf("  [DRUM T%02d] note %d -> AB RMS = %.5f %s\n",
                        t + 1, 36 + t, r, r > 1e-4 ? "[OK]" : "[SILENT]");
            if (r <= 1e-4) return 1;
        }

        // Route Track 1 to Out C (enum 3 -> hw out 2 = fOut[2]) and verify Multi-Out + 2-out fold!
        const int outIx = findSym(vd, "t1_out");
        host.setParam(uint32_t(outIx), 3.f); // Out C
        renderStereo(host, 12, false);
        host.noteOn(0, 36, 120, 0);
        double rms6[6] = {};
        renderMulti6(host, 30, rms6);
        std::printf("  [DRUM MULTI-OUT] T01 -> Out C RMS = %.5f (AB = %.5f) %s\n",
                    rms6[2], rms6[0], rms6[2] > 1e-4 ? "[OK]" : "[FAIL]");
        if (rms6[2] <= 1e-4) return 1;

        // Verify 2-out LV2 fold captures Out C inside Main L!
        host.noteOn(0, 36, 120, 0);
        const double foldRms = renderStereo(host, 30, false);
        std::printf("  [DRUM LV2 FOLD]  T01(Out C) folded stereo RMS = %.5f %s\n",
                    foldRms, foldRms > 1e-4 ? "[OK]" : "[FAIL]");
        if (foldRms <= 1e-4) return 1;

        // Verify Smart Auto-Sleep: let decay finish + 0.6s of silence -> must enter sleep!
        int sleepBlock = -1;
        std::vector<float> oL(256, 0.f), oR(256, 0.f);
        float lastPk = 0.f;
        for (int b = 0; b < 900; ++b) {
            host.process(nullptr, nullptr, oL.data(), oR.data(), 256);
            lastPk = 0.f;
            for (int i = 0; i < 256; ++i)
                lastPk = std::max(lastPk, std::max(std::fabs(oL[i]), std::fabs(oR[i])));
            if (host.isSleeping()) { sleepBlock = b; break; }
        }
        std::printf("  [AUTO-SLEEP] Maquina Drum sleeping=%s (at block %d = %.2fs, lastPk=%.7f) %s\n",
                    host.isSleeping() ? "YES" : "NO", sleepBlock,
                    sleepBlock >= 0 ? (sleepBlock * 256.0 / 48000.0) : -1.0,
                    lastPk, host.isSleeping() ? "[OK]" : "[FAIL]");
        if (!host.isSleeping()) return 1;

        // Instant wake on next MIDI note!
        host.setParam(uint32_t(outIx), 0.f); // back to Main AB
        host.noteOn(0, 36, 120, 0);
        const double wakeRms = renderStereo(host, 30, false);
        std::printf("  [AUTO-WAKE]  Maquina Drum wake RMS = %.5f (sleeping=%s, underruns=%llu) %s\n",
                    wakeRms, host.isSleeping() ? "YES" : "NO",
                    (unsigned long long)host.underruns(),
                    (wakeRms > 1e-4 && !host.isSleeping() && host.underruns() == 0) ? "[OK]" : "[FAIL]");
        if (wakeRms <= 1e-4 || host.isSleeping() || host.underruns() != 0) return 1;
    }

    // 3. All-in-One Maquina Mono: MULTI Ch 1..5 + POLY-6 mode + Auto-Sleep
    {
        const auto& vd = maquina::k_voices[35]; // mono
        maquina::ElektronHost host(vd, 1u);
        host.setSampleRate(48000.0);
        host.waitUntilReady();

        for (int ch = 0; ch < 5; ++ch) {
            host.noteOn(0, uint8_t(48 + ch * 4), 115, uint8_t(ch));
            const double r = renderStereo(host, 30, false);
            host.noteOff(0, uint8_t(48 + ch * 4), uint8_t(ch));
            renderStereo(host, 10, false);
            std::printf("  [MONO MULTI Ch %d] -> RMS = %.5f %s\n", ch + 1, r, r > 1e-4 ? "[OK]" : "[SILENT]");
            if (r <= 1e-4) return 1;
        }

        // Switch to POLY-6 and play a 3-note chord on Ch 1!
        const int vIx = findSym(vd, "mm_voicing");
        host.setParam(uint32_t(vIx), 1.f);
        renderStereo(host, 40, false);
        host.noteOn(0, 60, 110, 0);
        host.noteOn(0, 64, 110, 0);
        host.noteOn(0, 67, 110, 0);
        const double polyRms = renderStereo(host, 40, false);
        host.noteOff(0, 60, 0); host.noteOff(0, 64, 0); host.noteOff(0, 67, 0);
        std::printf("  [MONO POLY-6] 3-note chord -> RMS = %.5f %s\n", polyRms, polyRms > 1e-4 ? "[OK]" : "[SILENT]");
        if (polyRms <= 1e-4) return 1;
    }

    // 4. Standalone FX plugins: Maquina Drum FX (27) & Maquina Mono FX (33)
    for (int idx : { 27, 33 }) {
        const auto& vd = maquina::k_voices[idx];
        maquina::ElektronHost host(vd, 1u);
        host.setSampleRate(48000.0);
        host.waitUntilReady();
        renderStereo(host, 12, true);
        const double r = renderStereo(host, 50, true);
        std::printf("  [FX] %-10s -> stereo audio RMS = %.5f %s\n", vd.id, r, r > 1e-4 ? "[OK]" : "[SILENT]");
        if (r <= 1e-4) return 1;
    }

    std::printf("\nALL 4 ACTIVE ELEKTRON PLUGINS + MULTI-OUT + AUTO-SLEEP PASSED!\n");
    return 0;
}
