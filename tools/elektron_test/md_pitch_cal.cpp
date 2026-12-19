// md_pitch_cal.cpp - Offline empirical 12-TET pitch calibration tool for Machinedrum OS 1.63.
// Sweeps PTCH (P1, CC 16) across tonal machines on a single warm-booted md::Device,
// measures fundamental Hz via YIN + parabolic interpolation, and generates
// elektron/engine/MdPitchTables.generated.hpp (pure constexpr LUTs, zero ROM data).
// SPDX-License-Identifier: GPL-3.0-only

#include "ElektronMachines.hpp"
#include "ElektronSysex.hpp"
#include "RomCache.hpp"

#include "mdLib/mddevice.h"
#include "mdLib/mdstate.h"
#include "mdLib/mdtypes.h"
#include "synthLib/plugin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr double kSampleRate = 44100.0;

void pushSysex(synthLib::Plugin& plugin, const std::vector<uint8_t>& bytes)
{
    synthLib::SMidiEvent ev(synthLib::MidiEventSource::Host);
    ev.sysex = bytes;
    plugin.addMidiEvent(ev);
}

void pushShort(synthLib::Plugin& plugin, uint8_t s, uint8_t d1, uint8_t d2)
{
    plugin.addMidiEvent({ synthLib::MidiEventSource::Host, s, d1, d2, 0 });
}

void runBlocks(synthLib::Plugin& plugin, uint32_t blocks, std::vector<float>* captureMono = nullptr)
{
    std::array<float, 256> zL{}, zR{};
    std::array<std::array<float, 256>, 6> out{};
    const synthLib::TAudioInputs ins{ zL.data(), zR.data(), nullptr, nullptr };
    synthLib::TAudioOutputs outs{};
    for (size_t c = 0; c < 6; ++c) outs[c] = out[c].data();
    std::vector<synthLib::SMidiEvent> midiOut;
    for (uint32_t b = 0; b < blocks; ++b) {
        plugin.process(ins, outs, 256, 120.0f, 0.0f, false);
        midiOut.clear();
        plugin.getMidiOut(midiOut);
        if (captureMono) {
            for (int i = 0; i < 256; ++i)
                captureMono->push_back(0.5f * (out[0][i] + out[1][i]));
        }
    }
}

// YIN fundamental frequency estimator with parabolic interpolation (25 Hz .. 4500 Hz)
struct PitchMeas {
    double hz = 0.0;
    double confidence = 1.0; // lower is better (< 0.25 = clean periodic)
    double rms = 0.0;
};

PitchMeas estimatePitchYin(const std::vector<float>& x, size_t start, size_t winLen,
                           double minHz = 26.0, double maxHz = 4200.0)
{
    PitchMeas res;
    if (start + winLen > x.size()) return res;

    // Remove DC and compute RMS
    double mean = 0.0;
    for (size_t i = 0; i < winLen; ++i) mean += x[start + i];
    mean /= double(winLen);
    std::vector<double> s(winLen);
    double sumSq = 0.0;
    for (size_t i = 0; i < winLen; ++i) {
        s[i] = double(x[start + i]) - mean;
        sumSq += s[i] * s[i];
    }
    res.rms = std::sqrt(sumSq / double(winLen));
    if (res.rms < 1e-4) return res;

    const size_t minTau = std::max<size_t>(4, size_t(std::floor(kSampleRate / maxHz)));
    const size_t maxTau = std::min<size_t>(winLen / 2 - 2, size_t(std::ceil(kSampleRate / minHz)));
    if (maxTau <= minTau + 4) return res;

    std::vector<double> d(maxTau + 2, 0.0);
    std::vector<double> cmnd(maxTau + 2, 1.0);
    double runningSum = 0.0;
    const size_t W = winLen / 2;

    for (size_t tau = 1; tau <= maxTau + 1; ++tau) {
        double sum = 0.0;
        for (size_t j = 0; j < W; ++j) {
            const double diff = s[j] - s[j + tau];
            sum += diff * diff;
        }
        d[tau] = sum;
        runningSum += sum;
        cmnd[tau] = (runningSum > 1e-12) ? (sum * double(tau) / runningSum) : 1.0;
    }

    // First local minimum below threshold 0.18, else global minimum in [minTau..maxTau]
    size_t bestTau = 0;
    double bestVal = 1e9;
    for (size_t tau = minTau; tau <= maxTau; ++tau) {
        if (cmnd[tau] < 0.18 && cmnd[tau] <= cmnd[tau - 1] && cmnd[tau] <= cmnd[tau + 1]) {
            bestTau = tau;
            bestVal = cmnd[tau];
            break;
        }
        if (cmnd[tau] < bestVal) {
            bestVal = cmnd[tau];
            bestTau = tau;
        }
    }
    if (bestTau < minTau || bestTau > maxTau) return res;

    // Parabolic refinement around bestTau
    const double y0 = cmnd[bestTau - 1];
    const double y1 = cmnd[bestTau];
    const double y2 = cmnd[bestTau + 1];
    const double denom = 2.0 * (y0 - 2.0 * y1 + y2);
    double betterTau = double(bestTau);
    if (std::fabs(denom) > 1e-12) {
        const double delta = std::clamp((y0 - y2) / denom, -0.5, 0.5);
        betterTau += delta;
    }
    res.hz = kSampleRate / betterTau;
    res.confidence = bestVal;
    return res;
}

double hzToMidi(double hz)
{
    return 69.0 + 12.0 * std::log2(hz / 440.0);
}

// Configure a machine on Track 0 for clean steady fundamental measurement
void prepMachineForCal(synthLib::Plugin& plugin, int idx)
{
    const auto& spec = maquina::elektron::kAllDrumMachines[idx];
    pushSysex(plugin, maquina::elektron::mdAssignMachine(0, spec.hwId, 2));
    runBlocks(plugin, 20);
    pushSysex(plugin, maquina::elektron::mdSetRouting(0, 6));
    pushShort(plugin, 0xB0, 8, 127);  // Track 0 level
    pushShort(plugin, 0xB0, 12, 0);   // Unmute
    pushShort(plugin, 0xB0, 31, 127); // Vol
    pushShort(plugin, 0xB0, 33, 0);   // Del send 0
    pushShort(plugin, 0xB0, 34, 0);   // Rev send 0
    pushShort(plugin, 0xB0, 36, 0);   // LFO depth 0
    pushShort(plugin, 0xB0, 30, 0);   // Dist 0
    pushShort(plugin, 0xB0, 24, 0);   // Flt base 0
    pushShort(plugin, 0xB0, 25, 127); // Flt width 127
    pushShort(plugin, 0xB0, 26, 0);   // Flt Q 0

    // Machine-specific clean steady tone setup (disable pitch ramps/noise/FM mod)
    if (idx == 1) { // GND-SN
        pushShort(plugin, 0xB0, 17, 100); // DEC
        pushShort(plugin, 0xB0, 18, 0);   // RAMP
        pushShort(plugin, 0xB0, 19, 0);   // RDEC
    } else if (idx == 3 || idx == 4 || idx == 6 || idx == 14) { // TRX-BD, B2, XT, XC
        pushShort(plugin, 0xB0, 17, 105); // DEC
        pushShort(plugin, 0xB0, 18, 0);   // RAMP
        pushShort(plugin, 0xB0, 19, 0);   // RDEC/HOLD
        pushShort(plugin, 0xB0, 20, 0);   // STRT/TICK/DAMP
        pushShort(plugin, 0xB0, 21, 0);   // NOIS/DIST
        pushShort(plugin, 0xB0, 22, 0);   // HARM/DIRT
        pushShort(plugin, 0xB0, 23, 0);   // CLIP/DIST
    } else if (idx == 5) { // TRX-SD
        pushShort(plugin, 0xB0, 17, 105); // DEC
        pushShort(plugin, 0xB0, 18, 120); // BUMP
        pushShort(plugin, 0xB0, 19, 0);   // BENV
        pushShort(plugin, 0xB0, 20, 0);   // SNAP
        pushShort(plugin, 0xB0, 23, 0);   // CLIP
    } else if (idx == 8 || idx == 9 || idx == 13) { // TRX-RS, CB, CL
        pushShort(plugin, 0xB0, 17, 105); // DEC
        pushShort(plugin, 0xB0, 18, 0);
        pushShort(plugin, 0xB0, 19, 0);
    } else if (idx >= 16 && idx <= 23) { // EFM-*
        pushShort(plugin, 0xB0, 17, 105); // DEC
        pushShort(plugin, 0xB0, 18, 0);   // RAMP / NOIS / MOD
        pushShort(plugin, 0xB0, 19, 0);   // RDEC / NDEC / HPF
        pushShort(plugin, 0xB0, 20, 0);   // MOD = 0 (pure carrier sine!)
        pushShort(plugin, 0xB0, 23, 0);   // MFB = 0
    } else if (idx >= 24 && idx <= 39) { // E12-*
        pushShort(plugin, 0xB0, 17, 110); // DEC
        pushShort(plugin, 0xB0, 18, 0);   // HP
        pushShort(plugin, 0xB0, 19, 0);   // HPQ
        pushShort(plugin, 0xB0, 20, 0);   // STRT
        pushShort(plugin, 0xB0, 21, 0);   // RTRG
        pushShort(plugin, 0xB0, 23, 64);  // BEND = neutral
    } else if (idx >= 40 && idx <= 48) { // PI-*
        pushShort(plugin, 0xB0, 17, 110); // DEC
        pushShort(plugin, 0xB0, 18, 32);  // HARD
        pushShort(plugin, 0xB0, 21, 0);   // DAMP
    }
    runBlocks(plugin, 6);
}

struct CalResult {
    bool hasPitch = false;
    bool calibratedConcert = false;
    uint8_t defaultCc = 64;
    double minMidi = 0.0;
    double maxMidi = 0.0;
    double medianCents = 0.0;
    std::array<double, 128> ccToMidi {}; // continuous MIDI note for each CC 0..127
    std::array<uint8_t, 128> lut {};     // MIDI note 0..127 -> best CC 0..127
};

// Build inverted LUT from a monotonic ccToMidi[128] curve
void buildLutFromCurve(CalResult& r)
{
    r.minMidi = r.ccToMidi[0];
    r.maxMidi = r.ccToMidi[127];
    std::vector<double> errs;
    for (int n = 0; n < 128; ++n) {
        if (double(n) <= r.ccToMidi[0]) {
            r.lut[n] = 0;
        } else if (double(n) >= r.ccToMidi[127]) {
            r.lut[n] = 127;
        } else {
            int bestCc = 0;
            double bestErr = 1e9;
            for (int c = 0; c < 128; ++c) {
                const double e = std::fabs(r.ccToMidi[c] - double(n));
                if (e < bestErr) { bestErr = e; bestCc = c; }
            }
            r.lut[n] = uint8_t(bestCc);
            errs.push_back(bestErr * 100.0);
        }
    }
    if (!errs.empty()) {
        std::sort(errs.begin(), errs.end());
        r.medianCents = errs[errs.size() / 2];
    }
}

// Sweep PTCH CC and fit a clean monotonic pitch curve
bool measureMachineCurve(synthLib::Plugin& plugin, int idx, CalResult& out)
{
    prepMachineForCal(plugin, idx);

    struct Pt { int cc; double midi; };
    std::vector<Pt> rawPts;

    // Sample 33 grid points: 0, 4, 8, ..., 124, 127
    std::vector<int> grid;
    for (int c = 0; c <= 124; c += 4) grid.push_back(c);
    grid.push_back(127);

    std::vector<float> audio;
    for (int cc : grid) {
        pushShort(plugin, 0xB0, 16, uint8_t(cc));
        runBlocks(plugin, 2);
        pushShort(plugin, 0x90, 36, 120);
        audio.clear();
        audio.reserve(256 * 14);
        runBlocks(plugin, 14, &audio); // 3584 samples (~81ms)

        // Skip first 512 samples (transient), measure 2800 samples
        const auto m = estimatePitchYin(audio, 512, 2800, 26.0, 4400.0);
        if (m.hz > 25.0 && m.confidence < 0.22 && m.rms > 1e-3) {
            rawPts.push_back({ cc, hzToMidi(m.hz) });
        }
        // Let decay settle briefly before next hit
        pushShort(plugin, 0x80, 36, 0);
        runBlocks(plugin, 4);
    }

    if (rawPts.size() < 8)
        return false;

    // Filter out octave-error outliers via local median slope & enforce strict monotonicity
    std::vector<Pt> clean;
    for (size_t i = 0; i < rawPts.size(); ++i) {
        if (clean.empty()) {
            clean.push_back(rawPts[i]);
            continue;
        }
        const double dm = rawPts[i].midi - clean.back().midi;
        const double dc = double(rawPts[i].cc - clean.back().cc);
        const double slope = dm / dc; // expected ~0.12 .. 0.65 semitones/CC
        if (slope >= 0.03 && slope <= 1.2) {
            clean.push_back(rawPts[i]);
        } else if (clean.size() == 1 && i + 1 < rawPts.size()) {
            // Maybe first point was an octave glitch; replace if next two agree
            const double dm2 = rawPts[i + 1].midi - rawPts[i].midi;
            const double dc2 = double(rawPts[i + 1].cc - rawPts[i].cc);
            if (dm2 / dc2 >= 0.05 && dm2 / dc2 <= 1.0) {
                clean[0] = rawPts[i];
            }
        }
    }

    if (clean.size() < 6)
        return false;

    // Piecewise linear interpolation across clean points + linear extrapolation at ends
    for (int c = 0; c < 128; ++c) {
        if (c <= clean.front().cc) {
            const double sl = (clean[1].midi - clean[0].midi) / double(clean[1].cc - clean[0].cc);
            out.ccToMidi[c] = clean[0].midi + sl * double(c - clean[0].cc);
        } else if (c >= clean.back().cc) {
            const size_t k = clean.size() - 1;
            const double sl = (clean[k].midi - clean[k - 1].midi) / double(clean[k].cc - clean[k - 1].cc);
            out.ccToMidi[c] = clean[k].midi + sl * double(c - clean[k].cc);
        } else {
            size_t j = 0;
            while (j + 1 < clean.size() && clean[j + 1].cc < c) ++j;
            const double t = double(c - clean[j].cc) / double(clean[j + 1].cc - clean[j].cc);
            out.ccToMidi[c] = clean[j].midi + t * (clean[j + 1].midi - clean[j].midi);
        }
    }
    buildLutFromCurve(out);
    out.calibratedConcert = true;
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    const std::string outPath = (argc > 1)
        ? argv[1]
        : "/home/biont/Work/drum02/elektron/engine/MdPitchTables.generated.hpp";

    const auto rom = maquina::elektron::RomCache::instance().getRom(false);
    if (!rom.valid()) {
        std::fprintf(stderr, "ERROR: Machinedrum OS 1.63 ROM not found!\n");
        return 1;
    }

    synthLib::DeviceCreateParams params;
    params.romData = *rom.data;
    params.romName = rom.path;
    params.customData = md::deviceCustomData(md::MachineModel::Machinedrum);
    if (const char* h = std::getenv("HOME")) {
        params.homePath = std::string(h) + "/.cache/maquina/elektron/";
    }

    std::vector<uint8_t> initialPatchRam;
    auto baseline = maquina::elektron::RomCache::instance().getBaselineState(false);
    if (baseline && !baseline->empty()) {
        std::vector<uint8_t> rawState;
        const std::vector<uint8_t>* sp = baseline.get();
        if (baseline->size() > 6 && (*baseline)[0] == 1 && (*baseline)[1] == 0 &&
            (*baseline)[2] == 'M' && (*baseline)[3] == 'D') {
            rawState.assign(baseline->begin() + 2, baseline->end());
            sp = &rawState;
        }
        md::DecodedState dec;
        if (md::decodeState(dec, *sp, *rom.data, md::MachineModel::Machinedrum, synthLib::StateTypeGlobal) &&
            dec.patchRam.size() == md::g_patchRamStateSize) {
            initialPatchRam = std::move(dec.patchRam);
        }
    }

    auto dev = std::make_unique<md::Device>(params, initialPatchRam);
    if (!dev || !dev->isValid()) {
        std::fprintf(stderr, "ERROR: md::Device init failed!\n");
        return 1;
    }
    auto plugin = std::make_unique<synthLib::Plugin>(dev.get(), [](synthLib::Device*) {});
    plugin->reserveMidiEventCapacity();
    plugin->setHostSamplerate(float(kSampleRate), float(md::g_samplerate));
    plugin->setResamplerMode(synthLib::Resampler::Mode::Legacy);
    plugin->setBlockSize(256);

    std::printf("Booting Machinedrum OS 1.63 for 12-TET calibration...\n");
    for (int b = 0; b < 5000; ++b) {
        runBlocks(*plugin, 1);
        if (!dev->isProjectStateRestorePending() && dev->getHardware().isFirmwareMidiReady())
            break;
    }
    runBlocks(*plugin, 180);
    dev->getHardware().getUC().setFrontPanel(nullptr);
    pushSysex(*plugin, maquina::elektron::mdSetNoteMap(36, 0));
    runBlocks(*plugin, 8);

    constexpr int N = int(maquina::elektron::kNumAllDrumMachines);
    std::array<CalResult, N> results {};

    // Identify which machines have PTCH on P1
    for (int i = 0; i < N; ++i) {
        const auto& spec = maquina::elektron::kAllDrumMachines[i];
        results[i].hasPitch = (std::strcmp(spec.pLabels[0], "PTCH") == 0);
        results[i].defaultCc = spec.pDefaults[0];
    }

    // Measure primary tonal machines directly from OS 1.63
    const std::vector<int> directMeasure = {
        1,              // GND-SN (pure sine reference)
        3, 4, 5, 6, 8, 9, 13, 14, // TRX pitched
        16, 17, 18, 20, 21,       // EFM tonal
        24, 27,                   // E12 PCM pitch ratio reference (BD, LT)
        40, 41, 42, 43, 45        // PI tonal
    };

    for (int idx : directMeasure) {
        const auto& spec = maquina::elektron::kAllDrumMachines[idx];
        const bool ok = measureMachineCurve(*plugin, idx, results[idx]);
        if (ok) {
            std::printf("  [%2d] %-7s : MEASURED  MIDI %.1f .. %.1f (median err %.1f cents)\n",
                        idx, spec.shortName, results[idx].minMidi, results[idx].maxMidi, results[idx].medianCents);
        } else {
            std::printf("  [%2d] %-7s : fallback to family curve\n", idx, spec.shortName);
        }
    }

    // Derive clean relative 12-TET pitch curves per family (centered at C3 = MIDI 60 for defaultCc)
    auto makeRelativeCurve = [](const CalResult& ref, uint8_t defCc, double fallbackStPerCc) {
        CalResult r;
        r.hasPitch = true;
        r.defaultCc = defCc;
        if (ref.calibratedConcert) {
            const double baseM = ref.ccToMidi[defCc];
            for (int c = 0; c < 128; ++c)
                r.ccToMidi[c] = 60.0 + (ref.ccToMidi[c] - baseM);
        } else {
            for (int c = 0; c < 128; ++c)
                r.ccToMidi[c] = 60.0 + double(c - int(defCc)) * fallbackStPerCc;
        }
        buildLutFromCurve(r);
        return r;
    };

    // Apply E12 measured sample-rate curve (from E12-LT or E12-BD) to all 16 E12-* machines centered at C3 = 64
    const CalResult& e12Ref = results[27].calibratedConcert ? results[27] : results[24];
    for (int i = 24; i <= 39; ++i) {
        results[i] = makeRelativeCurve(e12Ref, results[i].defaultCc, 48.0 / 127.0);
        std::printf("  [%2d] %-7s : E12 12-TET relative (C3=CC%u, range %.1f..%.1f, err %.1fc)\n",
                    i, maquina::elektron::kAllDrumMachines[i].shortName,
                    results[i].defaultCc, results[i].minMidi, results[i].maxMidi, results[i].medianCents);
    }

    // Fill any unmeasured/fallback tonal machines from their family reference
    const CalResult& trxRef = results[6].calibratedConcert ? results[6] : results[1];
    const CalResult& efmRef = results[18].calibratedConcert ? results[18] : results[16];
    const CalResult& piRef  = results[42].calibratedConcert ? results[42] : results[40];

    for (int i = 0; i < N; ++i) {
        if (!results[i].hasPitch || results[i].calibratedConcert) continue;
        if (i >= 24 && i <= 39) continue; // already filled E12
        if (i >= 3 && i <= 15) {
            results[i] = makeRelativeCurve(trxRef, results[i].defaultCc, 0.5);
        } else if (i >= 16 && i <= 23) {
            results[i] = makeRelativeCurve(efmRef, results[i].defaultCc, 0.5);
        } else if (i >= 40 && i <= 48) {
            results[i] = makeRelativeCurve(piRef, results[i].defaultCc, 0.5);
        } else {
            results[i] = makeRelativeCurve(results[1], results[i].defaultCc, 0.5);
        }
        std::printf("  [%2d] %-7s : family curve (range %.1f..%.1f)\n",
                    i, maquina::elektron::kAllDrumMachines[i].shortName,
                    results[i].minMidi, results[i].maxMidi);
    }

    // Write MdPitchTables.generated.hpp
    std::ofstream f(outPath);
    if (!f) {
        std::fprintf(stderr, "ERROR: cannot open %s for writing\n", outPath.c_str());
        return 1;
    }

    f << "// Generated by tools/elektron_test/md_pitch_cal.cpp — DO NOT EDIT BY HAND.\n"
      << "// Calibrated 12-TET MIDI-note -> PTCH CC (0..127) lookup tables for all 49\n"
      << "// Machinedrum machines in kAllDrumMachines[]. Contains zero ROM data.\n"
      << "// SPDX-License-Identifier: GPL-3.0-only\n"
      << "#pragma once\n\n"
      << "#include <algorithm>\n"
      << "#include <cmath>\n"
      << "#include <cstdint>\n\n"
      << "namespace maquina {\n"
      << "namespace elektron {\n\n"
      << "struct MdPitchTable {\n"
      << "    bool hasPitch;\n"
      << "    uint8_t defaultCc;\n"
      << "    uint8_t lut[128]; // MIDI note 0..127 -> calibrated PTCH CC 0..127\n"
      << "};\n\n"
      << "inline constexpr MdPitchTable kMdPitchTables[" << N << "] = {\n";

    for (int i = 0; i < N; ++i) {
        const auto& spec = maquina::elektron::kAllDrumMachines[i];
        const auto& r = results[i];
        f << "    // [" << i << "] " << spec.shortName
          << (r.hasPitch ? (r.calibratedConcert ? " (concert 12-TET)" : " (family 12-TET)") : " (unpitched)")
          << "\n";
        f << "    { " << (r.hasPitch ? "true" : "false") << ", " << int(r.defaultCc) << ", {\n";
        for (int row = 0; row < 8; ++row) {
            f << "        ";
            for (int col = 0; col < 16; ++col) {
                const int n = row * 16 + col;
                f << int(r.lut[n]);
                if (n < 127) f << ",";
                if (col < 15) f << " ";
            }
            f << "\n";
        }
        f << "    } }" << (i + 1 < N ? "," : "") << "\n";
    }

    f << "};\n\n"
      << "inline bool mdMachineHasPitch(int machineIdx)\n"
      << "{\n"
      << "    return machineIdx >= 0 && machineIdx < " << N << " && kMdPitchTables[machineIdx].hasPitch;\n"
      << "}\n\n"
      << "// Map incoming MIDI note + P1 knob coarse transpose + Pitch Bend (semitones) -> calibrated PTCH CC\n"
      << "inline uint8_t mdKeytrackCc(int machineIdx, int midiNote, uint8_t knobP1, float bendSemitones)\n"
      << "{\n"
      << "    if (!mdMachineHasPitch(machineIdx)) return knobP1;\n"
      << "    const auto& tbl = kMdPitchTables[machineIdx];\n"
      << "    // P1 knob acts as coarse transpose around the machine's default PTCH (~2 CC steps / semitone)\n"
      << "    const float transposeSt = float(int(knobP1) - int(tbl.defaultCc)) * 0.5f;\n"
      << "    const float noteF = std::clamp(float(midiNote) + transposeSt + bendSemitones, 0.0f, 127.0f);\n"
      << "    const int n0 = int(std::floor(noteF));\n"
      << "    const int n1 = std::min(127, n0 + 1);\n"
      << "    const float frac = noteF - float(n0);\n"
      << "    const float ccF = float(tbl.lut[n0]) + frac * (float(tbl.lut[n1]) - float(tbl.lut[n0]));\n"
      << "    return uint8_t(std::clamp(int(std::lround(ccF)), 0, 127));\n"
      << "}\n\n"
      << "} // namespace elektron\n"
      << "} // namespace maquina\n";

    std::printf("\nWrote %s\n", outPath.c_str());
    return 0;
}
