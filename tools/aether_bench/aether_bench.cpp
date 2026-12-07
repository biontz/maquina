// aether_bench - Maquina Aether & Aether FX CPU load per algorithm/scenario,
// with Raspberry Pi 4 (x5) and Pi 5 (x2.5) estimates.
//
//   aether_bench [--seconds S] [--pi4-factor F]
//
// SPDX-License-Identifier: GPL-3.0-only
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "AetherEngine.hpp"

using namespace maquina::aether;

namespace {

struct Scenario {
    const char* name;
    bool isFx;
    const char* what;
    void (*setup)(Params&);
};

const Scenario kScenarios[] = {
    { "algo0", false, "Dual Analog + Chamber (Shimmer Off)", [](Params& p) { p.algorithm = 0; p.drone = true; } },
    { "algo1", false, "Wavefold Pair + Diffuse (FUSE audio-rate mod)",
      [](Params& p) { p.algorithm = 1; p.drone = true; p.fuse = -0.7f; p.warp = 0.6f; } },
    { "algo2", false, "WT Phase Mod + Chamber (4 oscs, Shimmer Off)",
      [](Params& p) { p.algorithm = 2; p.drone = true; p.warp = 0.6f; p.fuse = -0.6f; } },
    { "algo3", false, "Diatonic Cluster + Diffuse (4 oscs, Shimmer Off)",
      [](Params& p) { p.algorithm = 3; p.drone = true; p.span = 0.75f; p.fuse = -0.5f; } },
    { "algo4", false, "Free Cluster + Chamber (4 oscs, Shimmer Off)",
      [](Params& p) { p.algorithm = 4; p.drone = true; p.span = 0.6f; p.cell = 0.5f; p.feed = 0.7f; } },
    { "algo5", false, "VOSIM Formant + Diffuse (dual formant, Shimmer Off)",
      [](Params& p) { p.algorithm = 5; p.drone = true; p.morph = 0.55f; p.scan = 0.6f; p.span = 0.4f; p.warp = 0.4f; } },
    { "algo6", false, "Vector Pad + Diffuse (4 corners + orbit, Shimmer Off)",
      [](Params& p) { p.algorithm = 6; p.drone = true; p.morph = 0.5f; p.scan = 0.5f; p.span = 0.7f; p.warp = -0.6f; } },
    { "algo7", false, "Additive 16-Partial + Chamber (stretch + comb, Shimmer Off)",
      [](Params& p) { p.algorithm = 7; p.drone = true; p.morph = 0.6f; p.scan = 0.5f; p.span = 0.5f; p.warp = -0.6f; } },
    { "algo8", false, "Supersaw Swarm + Diffuse (7 oscs + sub/5th, Shimmer Off)",
      [](Params& p) { p.algorithm = 8; p.drone = true; p.morph = 0.5f; p.scan = 0.7f; p.span = 0.7f; p.warp = 0.5f; } },
    { "algo9", false, "Bowed String + Diffuse (dual waveguide, Shimmer Off)",
      [](Params& p) { p.algorithm = 9; p.drone = true; p.morph = 0.6f; p.scan = 0.4f; p.span = 0.75f; p.warp = -0.5f; } },
    { "algo10", false, "Modal Resonator + Chamber (6x2 TPT SVF, Shimmer Off)",
      [](Params& p) { p.algorithm = 10; p.drone = true; p.morph = 0.75f; p.scan = 0.6f; p.span = 0.5f; p.warp = -0.5f; } },
    { "algo11", false, "Through-Zero FM + Chamber (2-pair TZFM, Shimmer Off)",
      [](Params& p) { p.algorithm = 11; p.drone = true; p.morph = 0.7f; p.scan = 0.65f; p.span = 0.5f; p.warp = 0.5f; } },
    { "algo12", false, "Phase Distortion + Diffuse (dual PD, Shimmer Off)",
      [](Params& p) { p.algorithm = 12; p.drone = true; p.morph = 0.6f; p.scan = 0.75f; p.span = 0.5f; p.warp = -0.5f; } },
    { "algo13", false, "Pulsar Cloud + Diffuse (overlap grains, Shimmer Off)",
      [](Params& p) { p.algorithm = 13; p.drone = true; p.morph = 0.55f; p.scan = 0.8f; p.span = 0.5f; p.warp = -0.5f; } },
    { "algo14", false, "Chaos Attractor + Chamber (dual RK2 Rossler, Shimmer Off)",
      [](Params& p) { p.algorithm = 14; p.drone = true; p.morph = 0.8f; p.scan = 0.75f; p.span = 0.6f; p.warp = 0.5f; } },
    { "algo15", false, "Aero Noise + Diffuse (4x TPT SVF + radio, Shimmer Off)",
      [](Params& p) { p.algorithm = 15; p.drone = true; p.morph = 0.7f; p.scan = 0.6f; p.span = 0.5f; p.warp = 0.5f; } },
    { "algo16", false, "Scanned Synth + Diffuse (64-mass ring, Shimmer Off)",
      [](Params& p) { p.algorithm = 16; p.drone = true; p.morph = 0.6f; p.scan = 0.65f; p.span = 0.5f; p.warp = -0.5f; } },
    { "algo17", false, "Stochastic Walk + Chamber (stochastic walk, Shimmer Off)",
      [](Params& p) { p.algorithm = 17; p.drone = true; p.morph = 0.7f; p.scan = 0.75f; p.span = 0.5f; p.warp = 0.4f; } },
    { "algo18", false, "Wave Terrain + Diffuse (3D surface orbit, Shimmer Off)",
      [](Params& p) { p.algorithm = 18; p.drone = true; p.morph = 0.65f; p.scan = 0.6f; p.span = 0.6f; p.warp = -0.6f; } },
    { "algo19", false, "Feedback Loop + Chamber (self-mod delay loop, Shimmer Off)",
      [](Params& p) { p.algorithm = 19; p.drone = true; p.morph = 0.75f; p.scan = 0.6f; p.span = 0.5f; p.warp = -0.6f; } },
    { "algo20", false, "Shift-Reg Chaos + Chamber (dual-VCO + shift reg + SVF, Shimmer Off)",
      [](Params& p) { p.algorithm = 20; p.drone = true; p.morph = 0.65f; p.scan = 0.55f; p.span = 0.6f; p.warp = 0.5f; } },
    { "algo21", false, "Dual Drone + Chamber (dual VCF + LFO, Shimmer Off)",
      [](Params& p) { p.algorithm = 21; p.drone = true; p.morph = 0.55f; p.scan = 0.45f; p.span = 0.6f; p.warp = -0.6f; } },
    { "algo22", false, "Organismic + Diffuse (4-voice hyper-FM, Shimmer Off)",
      [](Params& p) { p.algorithm = 22; p.drone = true; p.morph = 0.65f; p.scan = 0.7f; p.span = 0.5f; p.warp = -0.5f; } },
    { "algo23", false, "Bytebeat CMOS + Chamber (CMOS logic, Shimmer Off)",
      [](Params& p) { p.algorithm = 23; p.drone = true; p.morph = 0.6f; p.scan = 0.5f; p.span = 0.5f; p.warp = -0.4f; } },
    { "chaos-mat", false, "Shift-Reg + Attractor + Wander + 4-Slot Matrix (Shimmer Off)",
      [](Params& p) {
          p.algorithm = 20; p.drone = true; p.morph = 0.65f; p.span = 0.6f; p.warp = 0.4f;
          p.matrix[0] = { uint8_t(ModSrc::ShiftReg), uint8_t(ModDst::Field), 0.6f, 0.1f };
          p.matrix[1] = { uint8_t(ModSrc::AttrX), uint8_t(ModDst::Morph), 0.5f, 0.f };
          p.matrix[2] = { uint8_t(ModSrc::WndJitter), uint8_t(ModDst::Cell), 0.5f, 0.f };
          p.matrix[3] = { uint8_t(ModSrc::AttrY), uint8_t(ModDst::ShiftRate), 0.4f, 0.f };
      } },
    { "worst-off", false, "Worst case Shimmer Off (Modal 6x2 + Chaos Matrix + FIELD + Hilbert)",
      [](Params& p) {
          p.algorithm = 10; p.drone = true; p.morph = 0.85f; p.span = 0.65f; p.warp = 0.7f; p.fuse = -0.8f;
          p.field = -0.3f; p.form = 0.9f; p.cell = 0.6f; p.feed = 0.8f; p.mix = 0.6f;
          p.matrix[0] = { uint8_t(ModSrc::ShiftReg), uint8_t(ModDst::Field), 0.5f, 0.1f };
          p.matrix[1] = { uint8_t(ModSrc::AttrX), uint8_t(ModDst::Morph), 0.5f, 0.f };
          p.matrix[2] = { uint8_t(ModSrc::WndJitter), uint8_t(ModDst::Cell), 0.5f, 0.f };
          p.shimmerOn = false;
      } },
    { "worst-shm", false, "Worst case Shimmer ON (Modal 6x2 + Chaos Matrix + Hilbert + Shimmer)",
      [](Params& p) {
          kScenarios[25].setup(p);
          p.shimmerOn = true; p.shimmerMix = 0.6f; p.shimmerDecay = 0.8f;
      } },
    { "fx-dif", true, "Aether FX Diffuse (Shimmer Off)",
      [](Params& p) { p.isFx = true; p.fxProcMode = ProcMode::Diffuse; p.fuse = -0.5f; p.field = -0.25f; p.cell = 0.3f; p.feed = 0.65f; } },
    { "fx-bbd", true, "Aether FX BBD Taps Ping-Pong (Shimmer Off)",
      [](Params& p) { p.isFx = true; p.fxProcMode = ProcMode::BbdTaps; p.fuse = -0.3f; p.field = -0.15f; p.form = 0.65f; p.feed = -0.7f; } },
    { "fx-shm", true, "Aether FX Diffuse + Shimmer ON",
      [](Params& p) { kScenarios[27].setup(p); p.shimmerOn = true; p.shimmerMix = 0.6f; } },
};

double cpuSeconds()
{
    timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
}

} // namespace

int main(int argc, char** argv)
{
    double seconds = 10.0, pi4Factor = 5.0;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (!std::strcmp(argv[i], "--pi4-factor") && i + 1 < argc) pi4Factor = std::atof(argv[++i]);
    }
    std::printf("%-10s %8s %7s %9s %9s  %s\n", "scenario", "ms/s", "host%", "Pi4 est", "Pi5 est", "what");
    const long blocks = long(seconds * kRate / kMaxBlock);
    float inL[kMaxBlock], inR[kMaxBlock], outL[kMaxBlock], outR[kMaxBlock];
    for (int i = 0; i < kMaxBlock; ++i) {
        inL[i] = 0.4f * std::sin(kTwoPi * 220.f * float(i) / kRateF);
        inR[i] = 0.4f * std::cos(kTwoPi * 330.f * float(i) / kRateF);
    }
    for (const Scenario& sc : kScenarios) {
        Engine e(7, sc.isFx);
        Params p;
        p.isFx = sc.isFx;
        sc.setup(p);
        e.setParams(p);
        if (!sc.isFx) e.setNote(48.f, 1.f, true);
        for (int w = 0; w < 500; ++w) e.render(sc.isFx ? inL : nullptr, sc.isFx ? inR : nullptr, outL, outR, kMaxBlock);
        const double t0 = cpuSeconds();
        for (long b = 0; b < blocks; ++b)
            e.render(sc.isFx ? inL : nullptr, sc.isFx ? inR : nullptr, outL, outR, kMaxBlock);
        const double dt = cpuSeconds() - t0;
        const double msPerS = 1000.0 * dt / seconds;
        const double loadPct = 100.0 * dt / seconds;
        std::printf("%-10s %8.2f %6.2f%% %8.1f%% %8.1f%%  %s\n",
                    sc.name, msPerS, loadPct, loadPct * pi4Factor, loadPct * (pi4Factor * 0.5), sc.what);
    }
    return 0;
}
