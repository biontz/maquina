// ensoniq_test.cpp - Verification & benchmark suite for Maquina ASR (EnsoniqHost).
// Tests:
//   1. Boot from ROMs + os353.img + cached instant restore
//   2. Interactive panel navigation (EFFECTS / EDIT / LOAD buttons update VFD)
//   3. Full saveMachineState / base64 / loadMachineState round-trip
//   4. Two-instance Musashi context-switching isolation
//   5. Smart Auto-Sleep entry and immediate wake-up on MIDI / button
//   6. Real-time CPU throughput benchmark at 48 kHz
// SPDX-License-Identifier: GPL-3.0-only

#include "EnsoniqHost.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace maquina::ensoniq;

namespace {

int g_fail = 0;

void check(bool cond, const char* msg)
{
    if (cond) {
        std::printf("  [OK]   %s\n", msg);
    } else {
        std::printf("  [FAIL] %s\n", msg);
        g_fail++;
    }
}

void runBlocks(EnsoniqHost& h, double seconds, double sr = 48000.0,
               const float* inL = nullptr, const float* inR = nullptr)
{
    constexpr uint32_t kBlk = 256;
    std::vector<float> out[8];
    float* ptrs[8];
    for (int c = 0; c < 8; ++c) {
        out[c].resize(kBlk, 0.0f);
        ptrs[c] = out[c].data();
    }
    const int blocks = static_cast<int>(std::ceil(seconds * sr / kBlk));
    for (int b = 0; b < blocks; ++b) {
        h.process(ptrs, 2, inL, inR, kBlk, nullptr, 0, false);
        for (uint32_t i = 0; i < kBlk; ++i) {
            if (!std::isfinite(out[0][i]) || !std::isfinite(out[1][i])) {
                std::printf("  [FAIL] non-finite output sample detected!\n");
                g_fail++;
                return;
            }
        }
    }
}

} // namespace

int main(int argc, char** argv)
{
    bool isQemu = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--qemu") == 0)
            isQemu = true;
    }
    std::printf("== Maquina ASR (EnsoniqHost) verification ==\n");

    // 1. Boot (first run caches OS 3.53; second host tests cached fast boot)
    EnsoniqHost h1;
    const auto t0 = std::chrono::steady_clock::now();
    const bool ok1 = h1.boot(48000.0);
    const double ms1 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  boot #1: %s (%.1f ms) disp=|%s| status=%s\n",
                ok1 ? "ok" : "FAIL", ms1, h1.snapshot().disp, h1.snapshot().statusText.c_str());
    check(ok1, "Host #1 booted with ASR-10 ROMs + OS 3.53");
    if (!ok1) {
        std::printf("  error: %s\n", h1.snapshot().errorText.c_str());
        return 1;
    }

    // 2. Panel button navigation updates VFD
    h1.setAutoSleep(false);
    const std::string dispBefore = h1.snapshot().disp;
    h1.tapButton(Btn::kEffects);
    runBlocks(h1, 0.35);
    const std::string dispFx = h1.snapshot().disp;
    std::printf("  after EFFECTS button: |%s|\n", dispFx.c_str());
    check(dispFx != dispBefore, "EFFECTS button updates ASR-10 VFD display");

    // 3. Full saveMachineState + base64 + loadMachineState round-trip
    const auto stateRaw = h1.saveMachineState();
    const std::string b64 = EnsoniqHost::base64Encode(stateRaw);
    const auto decoded = EnsoniqHost::base64Decode(b64);
    std::printf("  save_state size: %zu bytes (base64 %zu chars)\n", stateRaw.size(), b64.size());
    check(!stateRaw.empty() && decoded == stateRaw, "Base64 state round-trip exact");

    // Navigate away, then restore state and verify VFD matches!
    h1.tapButton(Btn::kSysMidi);
    runBlocks(h1, 0.35);
    const std::string dispSys = h1.snapshot().disp;
    std::printf("  after SYS/MIDI button: |%s|\n", dispSys.c_str());
    check(dispSys != dispFx, "SYS/MIDI button navigates away from EFFECTS");

    const bool restOk = h1.loadMachineState(decoded);
    runBlocks(h1, 0.05);
    const std::string dispRest = h1.snapshot().disp;
    std::printf("  after state restore:   |%s|\n", dispRest.c_str());
    check(restOk && dispRest == dispFx, "Machine state restore brings back exact VFD page");

    // 4. Second instance cached fast boot + multi-instance context isolation
    EnsoniqHost h2;
    const auto t2 = std::chrono::steady_clock::now();
    const bool ok2 = h2.boot(48000.0);
    const double ms2 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t2).count();
    std::printf("  boot #2 (cached): %s (%.1f ms) disp=|%s|\n",
                ok2 ? "ok" : "FAIL", ms2, h2.snapshot().disp);
    check(ok2 && ms2 < 500.0, "Cached second-instance boot is fast (< 500 ms)");

    // Interleave blocks of h1 (on EFFECTS) and h2 (on LOAD)
    h2.setAutoSleep(false);
    h2.tapButton(Btn::kLoad);
    for (int i = 0; i < 60; ++i) {
        runBlocks(h1, 0.01);
        runBlocks(h2, 0.01);
    }
    std::printf("  interleaved h1=|%s|  h2=|%s|\n", h1.snapshot().disp, h2.snapshot().disp);
    check(std::string(h1.snapshot().disp) != std::string(h2.snapshot().disp),
          "Two instances keep independent 68000/OS state when interleaved");

    // 5. Smart Auto-Sleep entry & MIDI wake-up
    h1.setAutoSleep(true);
    runBlocks(h1, 2.3);
    check(h1.isSleeping(), "Smart Auto-Sleep engages after >2s idle silence");

    // Wake with a MIDI Note On
    float outL[256] = {}, outR[256] = {};
    float* outPtrs[2] = { outL, outR };
    MidiEvent noteOn{ 0, { 0x90, 60, 100 }, 3 };
    h1.process(outPtrs, 2, nullptr, nullptr, 256, &noteOn, 1, false);
    check(!h1.isSleeping(), "Smart Auto-Sleep wakes immediately on MIDI input");

    // 6. Real-time CPU throughput benchmark (3.0 s audio at 48 kHz, sleep disabled)
    h1.setAutoSleep(false);
    const auto tb0 = std::chrono::steady_clock::now();
    runBlocks(h1, 3.0, 48000.0);
    const double wallSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tb0).count();
    const double cpuPct = (wallSec / 3.0) * 100.0;
    std::printf("  CPU bench (48 kHz, 3.0s audio): %.3f s wall -> %.1f%% of 1 core (%.1fx realtime)\n",
                wallSec, cpuPct, 3.0 / std::max(1e-6, wallSec));
    if (!isQemu)
        check(wallSec < 3.0, "Emulation runs faster than real time");

    std::printf("== Result: %s ==\n", g_fail == 0 ? "PASS" : "FAIL");
    return g_fail == 0 ? 0 : 1;
}
