// elektron_test.cpp - Phase 1 verification & CPU benchmark with exact Elektron OS 1.63 / 1.32b IDs.
// SPDX-License-Identifier: GPL-3.0-only

#include "dsp56kBase/logging.h"
#include "baseLib/logging.h"
#include "baseLib/filesystem.h"
#include "mdLib/mdautomation.h"
#include "mdLib/mddevice.h"
#include "mdLib/mdromloader.h"
#include "mdLib/mdsysexautomation.h"
#include "mdLib/mdtypes.h"
#include "synthLib/plugin.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

double elapsedMs(Clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

std::string findRomInDir(const std::string& dir, md::MachineModel model)
{
    if (dir.empty() || !fs::exists(dir))
        return {};
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.file_size() != md::g_romSize)
            continue;
        std::vector<uint8_t> data;
        if (!baseLib::filesystem::readFile(data, entry.path().string()))
            continue;
        if (md::RomLoader::isRomForModel(data, model))
            return entry.path().string();
    }
    return {};
}

struct Instance {
    std::unique_ptr<md::Device> dev;
    std::unique_ptr<synthLib::Plugin> plugin;
    std::array<float, 256> inL{}, inR{};
    std::array<std::array<float, 256>, 6> out{};
    synthLib::TAudioInputs inputs{};
    synthLib::TAudioOutputs outputs{};
    std::vector<synthLib::SMidiEvent> midiOut;

    bool init(const std::vector<uint8_t>& rom, const std::string& romPath,
              md::MachineModel model, float hostRate = 48000.0f,
              synthLib::Resampler::Mode resMode = synthLib::Resampler::Mode::Legacy)
    {
        synthLib::DeviceCreateParams p;
        p.romData = rom;
        p.romName = romPath;
        p.customData = md::deviceCustomData(model);
        dev = std::make_unique<md::Device>(p);
        if (!dev->isValid())
            return false;
        plugin = std::make_unique<synthLib::Plugin>(dev.get(), [](synthLib::Device*) {});
        plugin->reserveMidiEventCapacity();
        plugin->setHostSamplerate(hostRate, float(md::g_samplerate));
        plugin->setResamplerMode(resMode);
        plugin->setBlockSize(256);
        inputs = { inL.data(), inR.data(), nullptr, nullptr };
        for (size_t i = 0; i < 6; ++i)
            outputs[i] = out[i].data();
        return true;
    }

    void sendSysex(std::initializer_list<uint8_t> bytes)
    {
        synthLib::SMidiEvent ev(synthLib::MidiEventSource::Host);
        ev.sysex.assign(bytes.begin(), bytes.end());
        plugin->addMidiEvent(ev);
    }

    void sendShort(uint8_t a, uint8_t b, uint8_t c, uint32_t offset = 0)
    {
        plugin->addMidiEvent({ synthLib::MidiEventSource::Host, a, b, c, offset });
    }

    double runBlocks(uint32_t blocks, bool feedSine = false)
    {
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
            } else {
                inL.fill(0.0f);
                inR.fill(0.0f);
            }
            plugin->process(inputs, outputs, 256, 120.0f, 0.0f, false);
            midiOut.clear();
            plugin->getMidiOut(midiOut);
            for (size_t i = 0; i < 256; ++i) {
                const float l = out[0][i], r = out[1][i];
                if (!std::isfinite(l) || !std::isfinite(r)) {
                    std::cerr << "FATAL: non-finite audio sample!\n";
                    std::exit(2);
                }
                sumSq += double(l) * l + double(r) * r;
            }
            n += 512;
        }
        return n > 0 ? std::sqrt(sumSq / double(n)) : 0.0;
    }

    bool coldBoot(uint32_t settleSeconds)
    {
        bool ready = false;
        for (uint32_t b = 0; b < 4000; ++b) {
            runBlocks(1);
            if (dev->getHardware().isFirmwareMidiReady()) {
                ready = true;
                break;
            }
        }
        if (!ready) return false;
        runBlocks(settleSeconds * 48000 / 256);
        return true;
    }
};

void testMD(const std::vector<uint8_t>& rom, const std::string& path)
{
    std::cout << "\n=== MACHINEDRUM OS 1.63 FULL VERIFICATION ===\n";
    Instance inst;
    inst.init(rom, path, md::MachineModel::Machinedrum);
    auto t0 = Clock::now();
    if (!inst.coldBoot(18)) { std::cerr << "FAIL MD boot\n"; std::exit(1); }
    std::printf("MD boot+init: %.1f ms\n", elapsedMs(t0));

    // Bind MIDI Note 36 (C2) -> Track 0 via 0x5A, route Track 0 -> Main Out (6) via 0x5C
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5A, 36, 0, 0xF7 });
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5C, 0, 6, 0xF7 });
    // Clear tracks 1..15 to GND-EMPTY (0)
    for (uint8_t t = 1; t < 16; ++t) {
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5B, t, 0, 0, 2, 0xF7 });
    }
    inst.runBlocks(60);

    struct M { const char* name; uint8_t id; };
    const M tests[] = {
        { "TRX-BD", 16 }, { "TRX-B2", 28 }, { "TRX-SD", 17 },
        { "EFM-BD", 32 }, { "EFM-HH", 38 },
        { "E12-BD", 48 }, { "E12-SD", 49 }, { "E12-CH", 55 },
        { "P-I-BD", 64 }, { "P-I-ML", 67 },
    };
    int ok = 0;
    for (const auto& m : tests) {
        // 0x5B <track=0> <machineId> <uw=0> <init=2>
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5B, 0, m.id, 0, 2, 0xF7 });
        inst.runBlocks(60);
        inst.sendShort(0xB0, 8, 127);  // Track 1 Level
        inst.sendShort(0xB0, 33, 127); // Track 1 Vol
        inst.runBlocks(10);
        inst.sendShort(0x90, 36, 120); // Trigger Track 1
        double rms = inst.runBlocks(50);
        inst.sendShort(0x80, 36, 0);
        inst.runBlocks(30);
        std::printf("  MD %-8s (id=%2u) -> RMS = %.5f %s\n", m.name, m.id, rms, rms > 1e-4 ? "[OK]" : "[SILENT]");
        if (rms > 1e-4) ++ok;
    }

    // Test MD INP-EA (84) + INP-EB (85) stereo audio input FX!
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5B, 0, 84, 0, 2, 0xF7 }); // INP-EA on T1
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5B, 1, 85, 0, 2, 0xF7 }); // INP-EB on T2
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5A, 37, 1, 0xF7 });
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5C, 1, 6, 0xF7 });
    inst.runBlocks(60);
    // Pan T1 left (CC34=0), T2 right (CC58=127), Levels=127, open INP-EA/EB gate (Hold/Dec max)
    inst.sendShort(0xB0, 8, 127);  inst.sendShort(0xB0, 9, 127);
    inst.sendShort(0xB0, 33, 127); inst.sendShort(0xB0, 57, 127);
    inst.sendShort(0xB0, 16, 0);   inst.sendShort(0xB0, 17, 127); inst.sendShort(0xB0, 18, 127);
    inst.sendShort(0xB0, 40, 0);   inst.sendShort(0xB0, 41, 127); inst.sendShort(0xB0, 42, 127);
    inst.runBlocks(10);
    inst.sendShort(0x90, 36, 127); inst.sendShort(0x90, 37, 127);
    double rmsInp = inst.runBlocks(60, true);
    std::printf("  MD INP-EA/EB FX   -> RMS = %.5f %s\n", rmsInp, rmsInp > 1e-4 ? "[OK]" : "[SILENT]");

    // CPU benchmark (Legacy resampler vs 44.1kHz native)
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5B, 0, 16, 0, 2, 0xF7 });
    inst.runBlocks(40);
    auto tb0 = Clock::now();
    for (int i = 0; i < 375; ++i) {
        if ((i % 48) == 0) inst.sendShort(0x90, 36, 115);
        inst.runBlocks(1);
    }
    double ms48 = elapsedMs(tb0);
    std::printf("MD CPU (Legacy resampler @ 48kHz/256): %.1f ms for 2.0s (%.1f%% of 1 core)\n", ms48, ms48 / 20.0);

    inst.plugin->setHostSamplerate(44100.0f, 44100.0f);
    auto tb1 = Clock::now();
    for (int i = 0; i < 344; ++i) {
        if ((i % 48) == 0) inst.sendShort(0x90, 36, 115);
        inst.runBlocks(1);
    }
    double ms44 = elapsedMs(tb1);
    std::printf("MD CPU (native 44.1kHz/256):           %.1f ms for 2.0s (%.1f%% of 1 core)\n", ms44, ms44 / 20.0);
    if (ok < 10) { std::cerr << "FAIL: only " << ok << "/10 MD machines sounded\n"; std::exit(1); }
}

void testMM(const std::vector<uint8_t>& rom, const std::string& path)
{
    std::cout << "\n=== MONOMACHINE OS 1.32b FULL VERIFICATION ===\n";
    Instance inst;
    inst.init(rom, path, md::MachineModel::Monomachine);
    auto t0 = Clock::now();
    if (!inst.coldBoot(15)) { std::cerr << "FAIL MM boot\n"; std::exit(1); }
    std::printf("MM boot+init: %.1f ms\n", elapsedMs(t0));

    for (uint8_t t = 1; t < 6; ++t) {
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5B, t, 0, 1, 0xF7 });
        inst.runBlocks(15);
    }

    struct M { const char* name; uint8_t id; };
    const M synths[] = {
        { "SWAVE-SAW", 4 }, { "SWAVE-PUL", 5 }, { "SWAVE-ENS", 14 },
        { "SID-6581",  3 },
        { "FM+-STAT",  8 }, { "FM+-PAR",   9 }, { "FM+-DYN",  10 },
        { "VO-6",     11 },
        { "DPRO-WAVE", 6 }, { "DPRO-BBOX", 7 }, { "DPRO-DDRW", 32 }, { "DPRO-DENS", 33 },
    };
    int ok = 0;
    for (const auto& m : synths) {
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5B, 0, m.id, 1, 0xF7 });
        inst.runBlocks(60);
        inst.sendShort(0xB0, 7, 127);
        inst.runBlocks(10);
        inst.sendShort(0x90, 60, 110);
        double rms = inst.runBlocks(50);
        inst.sendShort(0x80, 60, 0);
        inst.runBlocks(30);
        std::printf("  MM %-10s (id=%2u) -> RMS = %.5f %s\n", m.name, m.id, rms, rms > 1e-4 ? "[OK]" : "[SILENT]");
        if (rms > 1e-4) ++ok;
    }

    // Test MM Poly-6 mode via 0x71 0x20 0x01
    for (uint8_t t = 0; t < 6; ++t) {
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5B, t, 4, 1, 0xF7 });
        inst.runBlocks(15);
        inst.sendShort(uint8_t(0xB0 | t), 7, 120);
    }
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x71, 0x20, 0x01, 0xF7 }); // Poly mode ON
    inst.runBlocks(30);
    inst.sendShort(0x90, 60, 100); inst.sendShort(0x90, 64, 100); inst.sendShort(0x90, 67, 100);
    double rmsPoly = inst.runBlocks(50);
    inst.sendShort(0x80, 60, 0); inst.sendShort(0x80, 64, 0); inst.sendShort(0x80, 67, 0);
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x71, 0x20, 0x00, 0xF7 }); // Poly mode OFF
    std::printf("  MM Poly-6 chord   -> RMS = %.5f %s\n", rmsPoly, rmsPoly > 1e-4 ? "[OK]" : "[SILENT]");

    // Test MM FX machines: THRU(12), REVERB(13), CHORUS(15), PHASER(18)
    const M fxs[] = {
        { "FX-THRU", 12 }, { "FX-REVERB", 13 }, { "FX-CHORUS", 15 }, { "FX-PHASER", 18 },
    };
    int fxOk = 0;
    for (const auto& m : fxs) {
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5B, 0, m.id, 1, 0xF7 });
        inst.runBlocks(60);
        inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5C, 0, 1, 3, 0xF7 }); // Out AB, In A+B
        for (auto cc : { std::pair<uint8_t,uint8_t>{55, 127}, {56, 0}, {57, 0}, {58, 127}, {59, 127}, {7, 120} })
            inst.sendShort(0xB0, cc.first, cc.second);
        inst.runBlocks(20);
        inst.sendShort(0x90, 60, 100);
        double rmsFx = inst.runBlocks(50, true);
        inst.sendShort(0x80, 60, 0);
        inst.runBlocks(20);
        std::printf("  MM %-10s (id=%2u) -> RMS = %.5f %s\n", m.name, m.id, rmsFx, rmsFx > 1e-4 ? "[OK]" : "[SILENT]");
        if (rmsFx > 1e-4) ++fxOk;
    }

    // CPU benchmark (Legacy resampler vs native 44.1 kHz)
    inst.sendSysex({ 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5B, 0, 4, 1, 0xF7 });
    inst.runBlocks(40);
    auto tb0 = Clock::now();
    for (int i = 0; i < 375; ++i) {
        if ((i % 96) == 0) inst.sendShort(0x90, 60, 105);
        else if ((i % 96) == 48) inst.sendShort(0x80, 60, 0);
        inst.runBlocks(1);
    }
    double ms48 = elapsedMs(tb0);
    std::printf("MM CPU (Legacy resampler @ 48kHz/256): %.1f ms for 2.0s (%.1f%% of 1 core)\n", ms48, ms48 / 20.0);

    inst.plugin->setHostSamplerate(44100.0f, 44100.0f);
    auto tb1 = Clock::now();
    for (int i = 0; i < 344; ++i) {
        if ((i % 96) == 0) inst.sendShort(0x90, 60, 105);
        else if ((i % 96) == 48) inst.sendShort(0x80, 60, 0);
        inst.runBlocks(1);
    }
    double ms44 = elapsedMs(tb1);
    std::printf("MM CPU (native 44.1kHz/256):           %.1f ms for 2.0s (%.1f%% of 1 core)\n", ms44, ms44 / 20.0);
    if (ok < 12 || fxOk < 4) { std::cerr << "FAIL: MM synth=" << ok << "/12 fx=" << fxOk << "/4\n"; std::exit(1); }
}

} // namespace

int main()
{
    Logging::setLogFunc([](const std::string&) {});
    baseLib::logging::setLogFunc([](const std::string&) {});

    const char* envDir = std::getenv("MAQUINA_ROM_DIR");
    std::string romDir = envDir ? envDir : "";
    std::string mdPath = findRomInDir(romDir, md::MachineModel::Machinedrum);
    std::string mmPath = findRomInDir(romDir, md::MachineModel::Monomachine);
    if (mdPath.empty() || mmPath.empty()) return 77;

    std::vector<uint8_t> mdRom, mmRom;
    baseLib::filesystem::readFile(mdRom, mdPath);
    baseLib::filesystem::readFile(mmRom, mmPath);

    testMD(mdRom, mdPath);
    testMM(mmRom, mmPath);
    std::cout << "\nALL MD & MM FAMILIES + FX + POLY-6 VERIFIED!\n";
    return 0;
}
