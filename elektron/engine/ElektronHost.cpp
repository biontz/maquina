// ElektronHost.cpp - Implementation of the shared Maquina DPF host over mdLib
// for single-engine/FX plugins and All-in-One multi-track Maquina Drum & Mono.
// SPDX-License-Identifier: GPL-3.0-only

#include "ElektronHost.hpp"
#include "ElektronSysex.hpp"
#include "RomCache.hpp"

#include "mdLib/mdautomation.h"
#include "mdLib/mddevice.h"
#include "mdLib/mdstate.h"
#include "mdLib/mdtypes.h"
#include "baseLib/filesystem.h"
#include "synthLib/plugin.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace maquina {

namespace {

inline uint8_t clamp7(int v)
{
    return uint8_t(v < 0 ? 0 : (v > 127 ? 127 : v));
}

inline bool isMmFxHwId(uint8_t hwId)
{
    return hwId == 12 || hwId == 13 || (hwId >= 15 && hwId <= 19);
}

void runSilentBlocks(synthLib::Plugin& plugin, uint32_t blocks)
{
    std::array<float, 256> zL{}, zR{};
    std::array<std::array<float, 256>, 6> out{};
    const synthLib::TAudioInputs ins{ zL.data(), zR.data(), nullptr, nullptr };
    synthLib::TAudioOutputs outs{};
    for (size_t i = 0; i < 6; ++i) outs[i] = out[i].data();
    std::vector<synthLib::SMidiEvent> midiOut;
    for (uint32_t b = 0; b < blocks; ++b) {
        plugin.process(ins, outs, 256, 120.0f, 0.0f, false);
        midiOut.clear();
        plugin.getMidiOut(midiOut);
    }
}

void pushSysex(synthLib::Plugin& plugin, const std::vector<uint8_t>& bytes)
{
    synthLib::SMidiEvent ev(synthLib::MidiEventSource::Host);
    ev.assignRawData(bytes.data(), bytes.size(), synthLib::MidiEventSource::Host, 0);
    plugin.addMidiEvent(ev);
}

void pushShort(synthLib::Plugin& plugin, uint8_t a, uint8_t b, uint8_t c, uint32_t offset = 0)
{
    plugin.addMidiEvent({ synthLib::MidiEventSource::Host, a, b, c, offset });
}

} // namespace

ElektronHost::ElektronHost(const VoiceDef& def, uint32_t /*seed*/)
    : fDef(def),
      fKind(elektron::pluginKindForVoice(def.voice)),
      fDefaults(def.numParams),
      fValues(def.numParams),
      fApplied(def.numParams, -9999)
{
    elektron::RomCache::silenceLoggers();
    fAppliedTrackModel.fill(-1);

    for (uint32_t i = 0; i < def.numParams; ++i) {
        const float d = float(def.params[i].def);
        fDefaults[i] = d;
        fValues[i].store(d, std::memory_order_relaxed);
    }

    // Defer spawning the boot worker until activate() (resetTiming()), process(), or
    // waitUntilReady() so DPF's CLAP dummy sPlugin and DAW metadata scanners never boot
    // an unused DSP56300+ColdFire emulator.
}

void ElektronHost::ensureBootStarted()
{
    if (fBootStarted.exchange(true, std::memory_order_acq_rel))
        return;
    const char* syncEnv = std::getenv("MAQUINA_ELEKTRON_SYNC_BOOT");
    if (syncEnv && std::strcmp(syncEnv, "1") == 0) {
        bootWorker();
    } else {
        fBootThread = std::thread([this]() { bootWorker(); });
    }
}

ElektronHost::~ElektronHost()
{
    fCancelBoot.store(true, std::memory_order_release);
    if (fBootThread.joinable())
        fBootThread.join();
    fRuntime.reset();
    fPendingMachine.reset();
}

void ElektronHost::waitUntilReady()
{
    ensureBootStarted();
    if (fBootThread.joinable())
        fBootThread.join();
    adoptReadyMachine();
}

void ElektronHost::bootWorker()
{
    const bool mono = isMono();
    const auto rom = elektron::RomCache::instance().getRom(mono);
    if (!rom.valid()) {
        fStatus.store(Status::NoRom, std::memory_order_release);
        return;
    }

    const auto model = mono ? md::MachineModel::Monomachine : md::MachineModel::Machinedrum;
    synthLib::DeviceCreateParams params;
    params.romData = *rom.data;
    params.romName = rom.path;
    params.customData = md::deviceCustomData(model);

    std::string cacheRoot;
    if (const char* h = std::getenv("HOME")) {
        cacheRoot = std::string(h) + "/.cache/maquina/elektron/";
        std::error_code ec;
        std::filesystem::create_directories(cacheRoot + "nvram", ec);
        params.homePath = cacheRoot;
    }

    std::vector<uint8_t> initialPatchRam;
    auto baseline = elektron::RomCache::instance().getBaselineState(mono);
    bool haveBaseline = false;
    if (baseline && !baseline->empty()) {
        std::vector<uint8_t> rawState;
        const std::vector<uint8_t>* statePtr = baseline.get();
        // Legacy cached snapshots from synthLib::Plugin::getState() carry a 2-byte prefix before "MDST"
        if (baseline->size() > 6 && (*baseline)[0] == 1 && (*baseline)[1] == 0 &&
            (*baseline)[2] == 'M' && (*baseline)[3] == 'D' &&
            (*baseline)[4] == 'S' && (*baseline)[5] == 'T') {
            rawState.assign(baseline->begin() + 2, baseline->end());
            statePtr = &rawState;
        }
        md::DecodedState decoded;
        if (md::decodeState(decoded, *statePtr, mono ? std::vector<uint8_t>{} : *rom.data,
                            model, synthLib::StateTypeGlobal) &&
            decoded.patchRam.size() == md::g_patchRamStateSize) {
            initialPatchRam = std::move(decoded.patchRam);
            haveBaseline = true;
            // Materialize UW factory flash cache from the baseline state if missing on disk
            if (!mono && decoded.containsFlash && !decoded.userFlash.empty() && !cacheRoot.empty()) {
                const std::string flashCachePath = cacheRoot + "nvram/md-uw-1.63-factory-v2.cache";
                if (!std::filesystem::exists(flashCachePath)) {
                    std::vector<uint8_t> cacheBytes;
                    if (md::encodeFactoryFlashCache(cacheBytes, decoded.userFlash, *rom.data) && !cacheBytes.empty()) {
                        baseLib::filesystem::writeFile(flashCachePath, cacheBytes);
                    }
                }
            }
        }
    }

    auto rt = std::make_unique<MachineRuntime>();
    rt->initialTrackModels.fill(-1);
    rt->dev = std::make_unique<md::Device>(params, initialPatchRam);
    if (!rt->dev || !rt->dev->isValid()) {
        fStatus.store(Status::Error, std::memory_order_release);
        return;
    }

    // Tune DSP56300 JIT for lower dispatch overhead while staying well inside the
    // 96-cycle ESSI0 inter-DSP link window (64 instr / 16 DO iterations).
    auto tuneDsp = [](md::Dsp& d) {
        auto cfg = d.dsp().getJit().getConfig();
        cfg.maxInstructionsPerBlock = 64;
        cfg.maxDoIterations = 16;
        cfg.getBlockConfig = nullptr;
        d.dsp().getJit().setConfig(cfg);
    };
    tuneDsp(rt->dev->getHardware().getDspMixer());
    tuneDsp(rt->dev->getHardware().getDspProducer());

    rt->plugin = std::make_unique<synthLib::Plugin>(rt->dev.get(), [](synthLib::Device*) {});
    rt->plugin->reserveMidiEventCapacity();
    const float rate = float(fHostRate.load(std::memory_order_relaxed));
    rt->plugin->setHostSamplerate(rate > 0.0f ? rate : 48000.0f, float(md::g_samplerate));
    rt->plugin->setResamplerMode(synthLib::Resampler::Mode::MameLofi);
    rt->plugin->setBlockSize(kMaxBlock);

    bool ready = false;
    for (uint32_t b = 0; b < 5000 && !fCancelBoot.load(std::memory_order_acquire); ++b) {
        runSilentBlocks(*rt->plugin, 1);
        if (!rt->dev->isProjectStateRestorePending() && rt->dev->getHardware().isFirmwareMidiReady()) {
            ready = true;
            break;
        }
    }
    if (!ready || fCancelBoot.load(std::memory_order_acquire)) {
        if (!fCancelBoot.load(std::memory_order_acquire))
            fStatus.store(Status::Error, std::memory_order_release);
        return;
    }

    // Disable unused hardware LCD/LED front-panel UART2 decoding once firmware handshake is done
    rt->dev->getHardware().getUC().setFrontPanel(nullptr);

    const bool haveMdFlashCache = mono || (!cacheRoot.empty() &&
        std::filesystem::exists(cacheRoot + "nvram/md-uw-1.63-factory-v2.cache"));

    if (!haveBaseline || !haveMdFlashCache) {
        const uint32_t settleBlocks = (mono ? 15u : 18u) * 48000u / 256u;
        for (uint32_t b = 0; b < settleBlocks && !fCancelBoot.load(std::memory_order_acquire); b += 8) {
            runSilentBlocks(*rt->plugin, std::min<uint32_t>(8, settleBlocks - b));
        }
        if (fCancelBoot.load(std::memory_order_acquire))
            return;

        if (!mono) {
            std::string cacheFile, cacheErr;
            md::FactoryFlashSnapshot flashSnap;
            if (rt->dev->captureFactoryFlashCachePersistence(cacheFile, flashSnap, cacheErr) &&
                !cacheFile.empty()) {
                if (flashSnap.cache.empty() && !flashSnap.baseline.empty()) {
                    md::encodeFactoryFlashCache(flashSnap.cache, flashSnap.baseline, *rom.data);
                }
                if (!flashSnap.cache.empty()) {
                    baseLib::filesystem::writeFile(cacheFile, flashSnap.cache);
                }
            }
            for (uint8_t t = 0; t < 16; ++t) {
                pushSysex(*rt->plugin, elektron::mdSetNoteMap(uint8_t(36 + t), t));
                pushSysex(*rt->plugin, elektron::mdSetRouting(t, 6));
                pushSysex(*rt->plugin, elektron::mdAssignMachine(t, 0, 2));
                if ((t & 3) == 3) runSilentBlocks(*rt->plugin, 16);
            }
            runSilentBlocks(*rt->plugin, 40);
        } else {
            for (uint8_t t = 0; t < 6; ++t) {
                pushSysex(*rt->plugin, elektron::mmAssignMachine(t, 0, 1));
                runSilentBlocks(*rt->plugin, 12);
            }
            pushSysex(*rt->plugin, elektron::mmSetPolyMode(false));
            runSilentBlocks(*rt->plugin, 20);
        }

        std::vector<uint8_t> snap;
        if (rt->dev->getState(snap, synthLib::StateTypeGlobal) && !snap.empty()) {
            elektron::RomCache::instance().saveBaselineState(mono, snap);
        }
    } else {
        // Warm boot with cached NVRAM + UW factory flash cache: short settle (~1s emulated audio)
        const uint32_t warmBlocks = 180u;
        for (uint32_t b = 0; b < warmBlocks && !fCancelBoot.load(std::memory_order_acquire); b += 8) {
            runSilentBlocks(*rt->plugin, std::min<uint32_t>(8u, warmBlocks - b));
        }
    }

    if (fCancelBoot.load(std::memory_order_acquire))
        return;

    rt->initialApplied.assign(fDef.numParams, -9999);

    if (fKind == elektron::PluginKind::DrumAll) {
        // Bind chromatic GM/Elektron notes C1..D#2 (36..51) -> Tracks 0..15
        for (uint8_t t = 0; t < 16; ++t) {
            pushSysex(*rt->plugin, elektron::mdSetNoteMap(uint8_t(36 + t), t));
            if ((t & 3) == 3) runSilentBlocks(*rt->plugin, 2);
        }

        // Assign non-empty tracks & pace-flush their parameters
        for (int t = 0; t < 16; ++t) {
            if (fCancelBoot.load(std::memory_order_acquire)) return;
            const int mIdx = int(trackValU8(t, elektron_par::kModel, 0));
            rt->initialTrackModels[t] = mIdx;
            if (mIdx <= 0) {
                // Keep OFF tracks un-assigned (baseline already GND-EMPTY), snapshot their params
                for (uint32_t i = 0; i < fDef.numParams; ++i) {
                    if (elektron_par::trackOf(fDef.params[i].fwPar) == t)
                        rt->initialApplied[i] = int(currentValU8(i));
                }
                continue;
            }
            const auto& spec = elektron::machineSpec(fKind, mIdx);
            pushSysex(*rt->plugin, elektron::mdAssignMachine(uint8_t(t), spec.hwId, 2));
            runSilentBlocks(*rt->plugin, 16);

            const uint8_t outBus = trackValU8(t, elektron_par::kTrackOutBus, 0);
            if (outBus != 0) {
                pushSysex(*rt->plugin, elektron::mdSetRouting(uint8_t(t), elektron::mdOutBusToHw(outBus)));
                runSilentBlocks(*rt->plugin, 2);
            }

            const bool lfoActive = trackValU8(t, elektron_par::kMdRtgBase + 6, 0) != 0;
            int burst = 0;
            for (uint32_t i = 0; i < fDef.numParams; ++i) {
                const uint16_t fw = fDef.params[i].fwPar;
                if (elektron_par::trackOf(fw) != t) continue;
                const uint16_t loc = elektron_par::localOf(fw);
                const uint8_t v = currentValU8(i);
                rt->initialApplied[i] = int(v);
                if (loc == elektron_par::kModel || loc == elektron_par::kTrackOutBus)
                    continue;
                if (loc == elektron_par::kTrackMute && v == 0)
                    continue;
                if (!lfoActive && loc >= elektron_par::kMdRtgBase + 5 && loc <= elektron_par::kMdLfoMode)
                    continue;
                applySingleParamTo(*rt->plugin, fw, v, false);
                if (++burst >= 8) {
                    runSilentBlocks(*rt->plugin, 2);
                    burst = 0;
                }
            }
            if (burst > 0) runSilentBlocks(*rt->plugin, 2);
        }

        // Flush global Master FX parameters (Delay, Reverb, MEQ, Dynamix)
        int burst = 0;
        for (uint32_t i = 0; i < fDef.numParams; ++i) {
            if (fCancelBoot.load(std::memory_order_acquire)) return;
            const uint16_t fw = fDef.params[i].fwPar;
            if (elektron_par::trackOf(fw) != -1) continue;
            const uint8_t v = currentValU8(i);
            rt->initialApplied[i] = int(v);
            applySingleParamTo(*rt->plugin, fw, v, false);
            if (++burst >= 8) {
                runSilentBlocks(*rt->plugin, 2);
                burst = 0;
            }
        }
        runSilentBlocks(*rt->plugin, 8);
    } else if (fKind == elektron::PluginKind::MonoAll) {
        const int vIx = paramIndexForFwPar(elektron_par::kVoicing);
        const bool poly = vIx >= 0 && fValues[vIx].load(std::memory_order_relaxed) >= 0.5f;
        rt->initialPoly = poly;

        auto skipMmInitParam = [&](int t, uint16_t loc, uint8_t v) -> bool {
            if (loc == elektron_par::kModel || loc == elektron_par::kTrackOutBus || loc == elektron_par::kTrackInBus)
                return true;
            if (loc == elektron_par::kTrackMute && v == 0)
                return true;
            if (loc >= 123 && loc <= 127 && trackValU8(t, 124, 0) == 0)
                return true;
            if (loc >= 130 && loc <= 137 && trackValU8(t, 137, 0) == 0)
                return true;
            if (loc >= 140 && loc <= 147 && trackValU8(t, 147, 0) == 0)
                return true;
            if (loc >= 150 && loc <= 157 && trackValU8(t, 157, 0) == 0)
                return true;
            return false;
        };

        if (poly) {
            const int m0 = int(trackValU8(0, elektron_par::kModel, 1));
            const auto& spec = elektron::machineSpec(fKind, m0);
            for (int t = 0; t < 6; ++t) {
                if (fCancelBoot.load(std::memory_order_acquire)) return;
                rt->initialTrackModels[t] = (t == 0) ? m0 : int(trackValU8(t, elektron_par::kModel, 0));
                pushSysex(*rt->plugin, elektron::mmAssignMachine(uint8_t(t), spec.hwId, 1));
                runSilentBlocks(*rt->plugin, 20);
                const uint8_t outBus = trackValU8(0, elektron_par::kTrackOutBus, 0);
                const uint8_t inBus = trackValU8(0, elektron_par::kTrackInBus, 0);
                applyTrackRoutingTo(*rt->plugin, t, outBus, inBus);
                pushShort(*rt->plugin, uint8_t(0xB0 | t), 7, trackValU8(0, elektron_par::kTrackLevel, 127));
            }
            pushSysex(*rt->plugin, elektron::mmSetPolyMode(true));
            runSilentBlocks(*rt->plugin, 12);

            // Snapshot all params and flush Track 0's params across all 6 voices
            int burst = 0;
            for (uint32_t i = 0; i < fDef.numParams; ++i) {
                const uint16_t fw = fDef.params[i].fwPar;
                const uint8_t v = currentValU8(i);
                rt->initialApplied[i] = int(v);
                if (elektron_par::trackOf(fw) != 0) continue;
                const uint16_t loc = elektron_par::localOf(fw);
                if (skipMmInitParam(0, loc, v))
                    continue;
                applySingleParamTo(*rt->plugin, fw, v, true);
                if (++burst >= 6) {
                    runSilentBlocks(*rt->plugin, 3);
                    burst = 0;
                }
            }
            runSilentBlocks(*rt->plugin, 8);
        } else {
            pushSysex(*rt->plugin, elektron::mmSetPolyMode(false));
            runSilentBlocks(*rt->plugin, 6);

            for (int t = 0; t < 6; ++t) {
                if (fCancelBoot.load(std::memory_order_acquire)) return;
                const int mIdx = int(trackValU8(t, elektron_par::kModel, 0));
                rt->initialTrackModels[t] = mIdx;
                if (mIdx <= 0) {
                    for (uint32_t i = 0; i < fDef.numParams; ++i) {
                        if (elektron_par::trackOf(fDef.params[i].fwPar) == t)
                            rt->initialApplied[i] = int(currentValU8(i));
                    }
                    continue;
                }
                const auto& spec = elektron::machineSpec(fKind, mIdx);
                pushSysex(*rt->plugin, elektron::mmAssignMachine(uint8_t(t), spec.hwId, 1));
                runSilentBlocks(*rt->plugin, 20);

                const uint8_t outBus = trackValU8(t, elektron_par::kTrackOutBus, 0);
                const uint8_t inBus = trackValU8(t, elektron_par::kTrackInBus, 0);
                applyTrackRoutingTo(*rt->plugin, t, outBus, inBus);
                runSilentBlocks(*rt->plugin, 2);

                int burst = 0;
                for (uint32_t i = 0; i < fDef.numParams; ++i) {
                    const uint16_t fw = fDef.params[i].fwPar;
                    if (elektron_par::trackOf(fw) != t) continue;
                    const uint16_t loc = elektron_par::localOf(fw);
                    const uint8_t v = currentValU8(i);
                    rt->initialApplied[i] = int(v);
                    if (skipMmInitParam(t, loc, v))
                        continue;
                    applySingleParamTo(*rt->plugin, fw, v, false);
                    if (++burst >= 8) {
                        runSilentBlocks(*rt->plugin, 2);
                        burst = 0;
                    }
                }
                if (burst > 0) runSilentBlocks(*rt->plugin, 2);

                // If this track hosts an internal FX machine, hold its amp gate open
                if (isMmFxHwId(spec.hwId)) {
                    pushShort(*rt->plugin, uint8_t(0x90 | t), 60, 120);
                    runSilentBlocks(*rt->plugin, 4);
                }
            }
            if (vIx >= 0) rt->initialApplied[vIx] = 0;
            runSilentBlocks(*rt->plugin, 8);
        }
    } else {
        // Single-engine / standalone FX plugins (DrumTrx..MonoFx)
        const int modelIdx = int(std::lround(
            paramIndexForFwPar(elektron_par::kModel) >= 0
                ? fValues[paramIndexForFwPar(elektron_par::kModel)].load(std::memory_order_relaxed)
                : 0.0f));
        const bool poly = paramIndexForFwPar(elektron_par::kVoicing) >= 0
            && fValues[paramIndexForFwPar(elektron_par::kVoicing)].load(std::memory_order_relaxed) >= 0.5f;

        const auto& spec = elektron::machineSpec(fKind, modelIdx);
        if (!mono) {
            pushSysex(*rt->plugin, elektron::mdSetNoteMap(36, 0));
            pushSysex(*rt->plugin, elektron::mdSetRouting(0, 6));
            if (fKind == elektron::PluginKind::DrumFx) {
                pushSysex(*rt->plugin, elektron::mdSetNoteMap(37, 1));
                pushSysex(*rt->plugin, elektron::mdSetRouting(1, 6));
                pushSysex(*rt->plugin, elektron::mdAssignMachine(0, spec.hwId, 2));
                pushSysex(*rt->plugin, elektron::mdAssignMachine(1, uint8_t(spec.hwId + 1), 2));
                runSilentBlocks(*rt->plugin, 60);
                pushShort(*rt->plugin, 0xB0, 8, 127);
                pushShort(*rt->plugin, 0xB0, 9, 127);
                pushShort(*rt->plugin, 0xB0, 33, 127);
                pushShort(*rt->plugin, 0xB0, 57, 127);
                pushShort(*rt->plugin, 0xB0, 34, 0);
                pushShort(*rt->plugin, 0xB0, 58, 127);
                runSilentBlocks(*rt->plugin, 10);
            } else {
                pushSysex(*rt->plugin, elektron::mdAssignMachine(0, spec.hwId, 2));
                runSilentBlocks(*rt->plugin, 60);
                pushSysex(*rt->plugin, elektron::mdSetMasterFx(0x5D, 0, 48));
                pushSysex(*rt->plugin, elektron::mdSetMasterFx(0x5D, 3, 44));
                pushSysex(*rt->plugin, elektron::mdSetMasterFx(0x5D, 7, 100));
                pushSysex(*rt->plugin, elektron::mdSetMasterFx(0x5E, 2, 64));
                pushSysex(*rt->plugin, elektron::mdSetMasterFx(0x5E, 7, 100));
                pushShort(*rt->plugin, 0xB0, 8, 127);
                runSilentBlocks(*rt->plugin, 10);
            }
        } else {
            if (fKind == elektron::PluginKind::MonoFx) {
                pushSysex(*rt->plugin, elektron::mmAssignMachine(0, spec.hwId, 1));
                runSilentBlocks(*rt->plugin, 60);
                pushSysex(*rt->plugin, elektron::mmSetRouting(0, 1, 3));
                pushShort(*rt->plugin, 0xB0, 7, 127);
                runSilentBlocks(*rt->plugin, 20);
            } else {
                const uint8_t nTracks = poly ? 6 : 1;
                for (uint8_t t = 0; t < nTracks; ++t) {
                    pushSysex(*rt->plugin, elektron::mmAssignMachine(t, spec.hwId, 1));
                    runSilentBlocks(*rt->plugin, 60);
                    pushShort(*rt->plugin, uint8_t(0xB0 | t), 7, 127);
                }
                pushSysex(*rt->plugin, elektron::mmSetPolyMode(poly));
                runSilentBlocks(*rt->plugin, 30);
            }
        }

        rt->initialModel = modelIdx;
        rt->initialPoly = poly;
        int burst = 0;
        for (uint32_t i = 0; i < fDef.numParams; ++i) {
            if (fCancelBoot.load(std::memory_order_acquire))
                return;
            const uint16_t fw = fDef.params[i].fwPar;
            if (fw == elektron_par::kModel || fw == elektron_par::kVoicing || fw == elektron_par::kKeyTrack)
                continue;
            const uint8_t v = currentValU8(i);
            rt->initialApplied[i] = int(v);
            applySingleParamTo(*rt->plugin, fw, v, poly);
            if (++burst >= 6) {
                runSilentBlocks(*rt->plugin, 8);
                burst = 0;
            }
        }
        if (fCancelBoot.load(std::memory_order_acquire))
            return;
        runSilentBlocks(*rt->plugin, 16);
        if (isFx()) {
            triggerFxGateOpenTo(*rt->plugin);
            runSilentBlocks(*rt->plugin, 16);
        }
    }

    if (fCancelBoot.load(std::memory_order_acquire))
        return;

    fPendingMachine = std::move(rt);
    fMachinePublished.store(true, std::memory_order_release);
    fStatus.store(Status::Ready, std::memory_order_release);
}

void ElektronHost::adoptReadyMachine()
{
    if (fRuntime || !fMachinePublished.load(std::memory_order_acquire))
        return;
    fRuntime = std::move(fPendingMachine);
    if (!fRuntime) return;

    fAppliedModel = fRuntime->initialModel;
    fAppliedPoly = fRuntime->initialPoly;
    fAppliedTrackModel = fRuntime->initialTrackModels;
    if (fRuntime->initialApplied.size() == fApplied.size())
        fApplied = fRuntime->initialApplied;

    fConfiguredRate = fHostRate.load(std::memory_order_relaxed);
    fRuntime->plugin->setHostSamplerate(float(fConfiguredRate), float(md::g_samplerate));
    fRuntime->plugin->setBlockSize(kMaxBlock);
    fSilentFrames = 0;
    fSleeping.store(false, std::memory_order_release);
    fParamsDirty.store(true, std::memory_order_release);
}

uint64_t ElektronHost::underruns() const
{
    if (!fRuntime || !fRuntime->dev) return 0;
    const auto& hw = fRuntime->dev->getHardware();
    return hw.hostAudioUnderflowCount() + hw.hostAudioOverflowCount();
}

void ElektronHost::setSampleRate(double hostRate)
{
    if (hostRate <= 0.0) return;
    fHostRate.store(hostRate, std::memory_order_relaxed);
}

void ElektronHost::setParam(uint32_t index, float value)
{
    if (index >= fValues.size()) return;
    if (fValues[index].exchange(value, std::memory_order_relaxed) != value)
        fParamsDirty.store(true, std::memory_order_release);
}

float ElektronHost::getParam(uint32_t index) const
{
    if (index >= fValues.size()) return 0.f;
    return fValues[index].load(std::memory_order_relaxed);
}

float ElektronHost::defaultParam(uint32_t index) const
{
    if (index >= fDefaults.size()) return 0.f;
    return fDefaults[index];
}

void ElektronHost::resetToDefaults()
{
    for (uint32_t i = 0; i < fDefaults.size(); ++i)
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
    fParamsDirty.store(true, std::memory_order_release);
}

void ElektronHost::setNoteFollowsPitch(bool on)
{
    const int ix = paramIndexForFwPar(elektron_par::kKeyTrack);
    if (ix >= 0)
        fValues[ix].store(on ? 1.f : 0.f, std::memory_order_relaxed);
}

bool ElektronHost::noteFollowsPitch() const
{
    const int ix = paramIndexForFwPar(elektron_par::kKeyTrack);
    return ix >= 0 && fValues[ix].load(std::memory_order_relaxed) >= 0.5f;
}

void ElektronHost::setTempo(double bpm)
{
    if (bpm >= 30.0 && bpm <= 300.0)
        fTempo.store(bpm, std::memory_order_relaxed);
}

void ElektronHost::resetTiming()
{
    fMidiCount = 0;
    fActiveNotes = 0;
    fSilentFrames = 0;
    fSleeping.store(false, std::memory_order_release);
    ensureBootStarted();
}

void ElektronHost::noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity, uint8_t channel)
{
    if (fMidiCount < kMidiQueueCap)
        fMidiQueue[fMidiCount++] = { frameOffset, MidiKind::NoteOn, uint8_t(channel & 0x0F), note, velocity, 0 };
}

void ElektronHost::noteOff(uint32_t frameOffset, uint8_t note, uint8_t channel)
{
    if (fMidiCount < kMidiQueueCap)
        fMidiQueue[fMidiCount++] = { frameOffset, MidiKind::NoteOff, uint8_t(channel & 0x0F), note, 0, 0 };
}

void ElektronHost::pitchBend(uint32_t frameOffset, int32_t value, uint8_t channel)
{
    if (fMidiCount < kMidiQueueCap)
        fMidiQueue[fMidiCount++] = { frameOffset, MidiKind::Bend, uint8_t(channel & 0x0F), 0, 0, value };
}

void ElektronHost::controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value, uint8_t channel)
{
    if (fMidiCount < kMidiQueueCap)
        fMidiQueue[fMidiCount++] = { frameOffset, MidiKind::Cc, uint8_t(channel & 0x0F), controller, value, 0 };
}

int ElektronHost::paramIndexForFwPar(uint16_t fwPar) const
{
    for (uint32_t i = 0; i < fDef.numParams; ++i) {
        if (fDef.params[i].fwPar == fwPar)
            return int(i);
    }
    return -1;
}

uint8_t ElektronHost::currentValU8(uint32_t index) const
{
    const VoiceParam& vp = fDef.params[index];
    const int raw = int(std::lround(fValues[index].load(std::memory_order_relaxed))) - vp.offset;
    return clamp7(std::clamp(raw, int(vp.fwMin), int(vp.fwMax)));
}

uint8_t ElektronHost::trackValU8(int track, uint16_t localPar, uint8_t fallback) const
{
    const int ix = paramIndexForFwPar(elektron_par::encodeTrack(track, localPar));
    return ix >= 0 ? currentValU8(uint32_t(ix)) : fallback;
}

void ElektronHost::sendSysex(const std::vector<uint8_t>& bytes)
{
    if (!fRuntime) return;
    pushSysex(*fRuntime->plugin, bytes);
}

void ElektronHost::sendShort(uint8_t status, uint8_t d1, uint8_t d2, uint32_t offset)
{
    if (!fRuntime) return;
    pushShort(*fRuntime->plugin, status, d1, d2, offset);
}

void ElektronHost::applyTrackRoutingTo(synthLib::Plugin& plugin, int track, uint8_t outBus, uint8_t inBus) const
{
    if (!isMono()) {
        pushSysex(plugin, elektron::mdSetRouting(uint8_t(track), elektron::mdOutBusToHw(outBus)));
    } else {
        pushSysex(plugin, elektron::mmSetRouting(uint8_t(track),
                                                 elektron::mmOutBusToMask(outBus),
                                                 elektron::mmInBusToMask(inBus)));
    }
}

void ElektronHost::applyModelAndVoicing(int modelIdx, bool poly)
{
    if (!fRuntime) return;
    const auto& spec = elektron::machineSpec(fKind, modelIdx);
    if (!isMono()) {
        if (fKind == elektron::PluginKind::DrumFx) {
            sendSysex(elektron::mdAssignMachine(0, spec.hwId, 2));
            sendSysex(elektron::mdAssignMachine(1, uint8_t(spec.hwId + 1), 2));
            fFxGateNeedsRetrig = true;
        } else {
            sendSysex(elektron::mdAssignMachine(0, spec.hwId, 2));
        }
    } else {
        if (fKind == elektron::PluginKind::MonoFx) {
            sendSysex(elektron::mmAssignMachine(0, spec.hwId, 1));
            sendSysex(elektron::mmSetRouting(0, 1, 3));
            fFxGateNeedsRetrig = true;
        } else {
            const uint8_t activeTracks = poly ? 6 : 1;
            for (uint8_t t = 0; t < 6; ++t) {
                const uint8_t id = t < activeTracks ? spec.hwId : 0;
                sendSysex(elektron::mmAssignMachine(t, id, 1));
            }
            sendSysex(elektron::mmSetPolyMode(poly));
        }
    }
    fAppliedModel = modelIdx;
    fAppliedPoly = poly;
    fPostSwitchSettleFrames = uint32_t(std::max(2048.0, fConfiguredRate * 0.065));
    fNeedsFullParamFlush = true;
}

void ElektronHost::triggerFxGateOpenTo(synthLib::Plugin& plugin) const
{
    if (fKind == elektron::PluginKind::DrumFx) {
        pushShort(plugin, 0xB0, 8, 127);
        pushShort(plugin, 0xB0, 9, 127);
        pushShort(plugin, 0xB0, 33, 127);
        pushShort(plugin, 0xB0, 57, 127);
        pushShort(plugin, 0xB0, 34, 0);
        pushShort(plugin, 0xB0, 58, 127);
        pushShort(plugin, 0x90, 36, 127);
        pushShort(plugin, 0x90, 37, 127);
    } else if (fKind == elektron::PluginKind::MonoFx) {
        pushSysex(plugin, elektron::mmSetRouting(0, 1, 3));
        pushShort(plugin, 0xB0, 7, 127);
        pushShort(plugin, 0x90, 60, 120);
    }
}

void ElektronHost::triggerFxGateOpen()
{
    if (!fRuntime) return;
    triggerFxGateOpenTo(*fRuntime->plugin);
    fFxGateNeedsRetrig = false;
}

void ElektronHost::applySingleParam(uint16_t fwPar, uint8_t val)
{
    if (!fRuntime) return;
    applySingleParamTo(*fRuntime->plugin, fwPar, val, fAppliedPoly);
}

void ElektronHost::applySingleParamTo(synthLib::Plugin& plugin, uint16_t fwPar, uint8_t val, bool poly) const
{
    const int trk = elektron_par::trackOf(fwPar);
    const uint16_t loc = elektron_par::localOf(fwPar);

    if (!isMono()) {
        // Machinedrum global Master FX (works for both DrumFx and DrumAll)
        if (loc >= elektron_par::kMdDelayBase && loc < elektron_par::kMdDelayBase + 8) {
            pushSysex(plugin, elektron::mdSetMasterFx(0x5D, uint8_t(loc - elektron_par::kMdDelayBase), val));
            return;
        }
        if (loc >= elektron_par::kMdRevBase && loc < elektron_par::kMdRevBase + 8) {
            pushSysex(plugin, elektron::mdSetMasterFx(0x5E, uint8_t(loc - elektron_par::kMdRevBase), val));
            return;
        }
        if (loc >= elektron_par::kMdMeqBase && loc < elektron_par::kMdMeqBase + 8) {
            pushSysex(plugin, elektron::mdSetMasterFx(0x5F, uint8_t(loc - elektron_par::kMdMeqBase), val));
            return;
        }
        if (loc >= elektron_par::kMdDynBase && loc < elektron_par::kMdDynBase + 8) {
            pushSysex(plugin, elektron::mdSetMasterFx(0x60, uint8_t(loc - elektron_par::kMdDynBase), val));
            return;
        }

        const uint8_t t = uint8_t(trk >= 0 ? (trk & 15) : 0);
        const uint8_t chStatus = uint8_t(0xB0 | elektron::mdTrackCh(t));
        const uint8_t baseCc = elektron::mdTrackBaseCc(t);
        const bool stereoFx = (fKind == elektron::PluginKind::DrumFx);

        if (loc == elektron_par::kTrackLevel) {
            pushShort(plugin, chStatus, elektron::mdTrackLevelCc(t), val);
            return;
        }
        if (loc == elektron_par::kTrackMute) {
            pushShort(plugin, chStatus, elektron::mdTrackMuteCc(t), val ? 127 : 0);
            return;
        }
        if (loc == elektron_par::kTrackOutBus) {
            pushSysex(plugin, elektron::mdSetRouting(t, elektron::mdOutBusToHw(val)));
            return;
        }
        if (loc >= elektron_par::kSynthBase && loc < elektron_par::kSynthBase + 8) {
            const uint8_t idx = uint8_t(loc - elektron_par::kSynthBase);
            pushShort(plugin, chStatus, uint8_t(baseCc + idx), val);
            if (stereoFx) pushShort(plugin, 0xB0, uint8_t(40 + idx), val);
            return;
        }
        if (loc >= elektron_par::kMdFxBase && loc < elektron_par::kMdFxBase + 8) {
            const uint8_t idx = uint8_t(loc - elektron_par::kMdFxBase);
            pushShort(plugin, chStatus, uint8_t(baseCc + 8 + idx), val);
            if (stereoFx) pushShort(plugin, 0xB0, uint8_t(48 + idx), val);
            return;
        }
        if (loc >= elektron_par::kMdRtgBase && loc < elektron_par::kMdRtgBase + 8) {
            const uint8_t idx = uint8_t(loc - elektron_par::kMdRtgBase);
            if (stereoFx && idx == 2) return;
            pushShort(plugin, chStatus, uint8_t(baseCc + 16 + idx), val);
            if (stereoFx) pushShort(plugin, 0xB0, uint8_t(56 + idx), val);
            return;
        }
        if (loc == elektron_par::kMdLfoDest)  { pushSysex(plugin, elektron::mdSetLfo(t, 1, val)); return; }
        if (loc == elektron_par::kMdLfoWave1) { pushSysex(plugin, elektron::mdSetLfo(t, 2, val)); return; }
        if (loc == elektron_par::kMdLfoWave2) { pushSysex(plugin, elektron::mdSetLfo(t, 3, val)); return; }
        if (loc == elektron_par::kMdLfoMode)  { pushSysex(plugin, elektron::mdSetLfo(t, 4, val)); return; }
        return;
    }

    // Monomachine
    const int t = trk >= 0 ? (trk & 7) : 0;
    if (loc == elektron_par::kTrackOutBus || loc == elektron_par::kTrackInBus) {
        const uint8_t outB = (loc == elektron_par::kTrackOutBus) ? val : trackValU8(t, elektron_par::kTrackOutBus, 0);
        const uint8_t inB  = (loc == elektron_par::kTrackInBus)  ? val : trackValU8(t, elektron_par::kTrackInBus, 0);
        if (fKind == elektron::PluginKind::MonoAll && poly && t == 0) {
            for (int k = 0; k < 6; ++k) applyTrackRoutingTo(plugin, k, outB, inB);
        } else {
            applyTrackRoutingTo(plugin, t, outB, inB);
        }
        return;
    }

    uint8_t cc = 255;
    uint8_t sendVal = val;
    if (loc == elektron_par::kTrackLevel)
        cc = 7;
    else if (loc == elektron_par::kTrackMute) {
        cc = 3;
        sendVal = val ? 127 : 0;
    } else if (loc >= elektron_par::kSynthBase && loc < elektron_par::kSynthBase + 8)
        cc = uint8_t(48 + (loc - elektron_par::kSynthBase));
    else if (loc >= elektron_par::kMmAmpBase && loc < elektron_par::kMmAmpBase + 8)
        cc = uint8_t(56 + (loc - elektron_par::kMmAmpBase));
    else if (loc >= elektron_par::kMmFltBase && loc < elektron_par::kMmFltBase + 8)
        cc = uint8_t(72 + (loc - elektron_par::kMmFltBase));
    else if (loc >= elektron_par::kMmFxBase && loc < elektron_par::kMmFxBase + 8)
        cc = uint8_t(80 + (loc - elektron_par::kMmFxBase));
    else if (loc >= elektron_par::kMmLfo1Base && loc < elektron_par::kMmLfo1Base + 8)
        cc = uint8_t(88 + (loc - elektron_par::kMmLfo1Base));
    else if (loc >= elektron_par::kMmLfo2Base && loc < elektron_par::kMmLfo2Base + 8)
        cc = uint8_t(104 + (loc - elektron_par::kMmLfo2Base));
    else if (loc >= elektron_par::kMmLfo3Base && loc < elektron_par::kMmLfo3Base + 8)
        cc = uint8_t(112 + (loc - elektron_par::kMmLfo3Base));

    if (cc != 255) {
        if (fKind == elektron::PluginKind::MonoAll) {
            if (poly) {
                if (t == 0) {
                    for (uint8_t k = 0; k < 6; ++k)
                        pushShort(plugin, uint8_t(0xB0 | k), cc, sendVal);
                }
            } else {
                pushShort(plugin, uint8_t(0xB0 | t), cc, sendVal);
            }
        } else {
            const uint8_t nTracks = (!isFx() && poly) ? 6 : 1;
            for (uint8_t k = 0; k < nTracks; ++k)
                pushShort(plugin, uint8_t(0xB0 | k), cc, sendVal);
        }
    }
}

void ElektronHost::applyTrackParams(int track)
{
    if (!fRuntime) return;
    for (uint32_t i = 0; i < fDef.numParams; ++i) {
        const uint16_t fw = fDef.params[i].fwPar;
        if (elektron_par::trackOf(fw) != track) continue;
        const uint16_t loc = elektron_par::localOf(fw);
        const uint8_t v = currentValU8(i);
        fApplied[i] = int(v);
        if (loc == elektron_par::kModel) continue;
        applySingleParam(fw, v);
    }
    if (fKind == elektron::PluginKind::MonoAll && !fAppliedPoly) {
        const auto& spec = elektron::machineSpec(fKind, fAppliedTrackModel[track]);
        if (isMmFxHwId(spec.hwId))
            sendShort(uint8_t(0x90 | track), 60, 120);
    }
}

void ElektronHost::applyAllParams()
{
    if (!fRuntime) return;
    if (!isMono()) {
        sendShort(0xB0, 8, 127);
        if (fKind == elektron::PluginKind::DrumFx)
            sendShort(0xB0, 9, 127);
    } else {
        const uint8_t nTracks = (!isFx() && fAppliedPoly) ? 6 : 1;
        for (uint8_t t = 0; t < nTracks; ++t)
            sendShort(uint8_t(0xB0 | t), 7, 127);
    }

    for (uint32_t i = 0; i < fDef.numParams; ++i) {
        const uint16_t fw = fDef.params[i].fwPar;
        if (fw == elektron_par::kModel || fw == elektron_par::kVoicing || fw == elektron_par::kKeyTrack)
            continue;
        const uint8_t v = currentValU8(i);
        fApplied[i] = int(v);
        applySingleParam(fw, v);
    }
    fNeedsFullParamFlush = false;
}

void ElektronHost::applyTempoIfChanged()
{
    const double bpm = fTempo.load(std::memory_order_relaxed);
    if (std::abs(bpm - fAppliedTempo) >= 0.25) {
        fAppliedTempo = bpm;
        sendSysex(elektron::setTempoSysex(isMono(), bpm));
    }
}

bool ElektronHost::hasPendingParamChanges() const
{
    if (fPostSwitchSettleFrames > 0 || fNeedsFullParamFlush || fTrackFlushMask != 0)
        return true;
    const double rate = fHostRate.load(std::memory_order_relaxed);
    if (rate > 0.0 && std::abs(rate - fConfiguredRate) > 1.0)
        return true;
    const double bpm = fTempo.load(std::memory_order_relaxed);
    if (std::abs(bpm - fAppliedTempo) >= 0.25)
        return true;
    if (!fParamsDirty.load(std::memory_order_acquire))
        return false;
    for (uint32_t i = 0; i < fDef.numParams; ++i) {
        const uint16_t fw = fDef.params[i].fwPar;
        const uint16_t loc = elektron_par::localOf(fw);
        if (loc == elektron_par::kKeyTrack) continue;
        if (int(currentValU8(i)) != fApplied[i])
            return true;
    }
    return false;
}

void ElektronHost::process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames)
{
    float* outs[2] = { outL, outR };
    processMulti(inL, inR, outs, 2, frames);
}

void ElektronHost::processMulti(const float* inL, const float* inR, float* const* outs, uint32_t numOut, uint32_t frames)
{
    if (!fBootStarted.load(std::memory_order_acquire))
        ensureBootStarted();
    adoptReadyMachine();

    if (!fRuntime) {
        for (uint32_t c = 0; c < numOut; ++c)
            if (outs[c]) std::memset(outs[c], 0, frames * sizeof(float));
        fMidiCount = 0;
        return;
    }

    // Check input peak (for FX wake-up)
    float inPeak = 0.0f;
    if (inL && inR) {
        for (uint32_t i = 0; i < frames; ++i) {
            const float a = std::fabs(inL[i]);
            const float b = std::fabs(inR[i]);
            if (a > inPeak) inPeak = a;
            if (b > inPeak) inPeak = b;
        }
    }

    // Smart Auto-Sleep: 0.0% CPU when completely silent & idle
    if (fSleeping.load(std::memory_order_relaxed)) {
        const bool wake = (fMidiCount > 0) || (inPeak >= 1e-5f) || hasPendingParamChanges();
        if (!wake) {
            for (uint32_t c = 0; c < numOut; ++c)
                if (outs[c]) std::memset(outs[c], 0, frames * sizeof(float));
            return;
        }
        fSleeping.store(false, std::memory_order_release);
        fSilentFrames = 0;
    }

    // Update host sample rate if changed
    const double rate = fHostRate.load(std::memory_order_relaxed);
    if (rate > 0.0 && std::abs(rate - fConfiguredRate) > 1.0) {
        fConfiguredRate = rate;
        fRuntime->plugin->setHostSamplerate(float(rate), float(md::g_samplerate));
    }

    // Handle model/voicing changes (skip full scan when no param changed)
    const bool paramsDirty = fParamsDirty.load(std::memory_order_acquire);
    if (paramsDirty) {
        if (fKind == elektron::PluginKind::DrumAll) {
            for (int t = 0; t < 16; ++t) {
                const int want = int(trackValU8(t, elektron_par::kModel, 0));
                if (want != fAppliedTrackModel[t]) {
                    const auto& spec = elektron::machineSpec(fKind, want);
                    sendSysex(elektron::mdAssignMachine(uint8_t(t), spec.hwId, 2));
                    fAppliedTrackModel[t] = want;
                    const int mIx = paramIndexForFwPar(elektron_par::encodeTrack(t, elektron_par::kModel));
                    if (mIx >= 0) fApplied[mIx] = want;
                    if (want > 0) {
                        fTrackFlushMask |= (1u << t);
                        fPostSwitchSettleFrames = uint32_t(std::max(2048.0, fConfiguredRate * 0.065));
                    }
                }
            }
        } else if (fKind == elektron::PluginKind::MonoAll) {
            const int vIx = paramIndexForFwPar(elektron_par::kVoicing);
            const bool wantPoly = vIx >= 0 && fValues[vIx].load(std::memory_order_relaxed) >= 0.5f;
            if (wantPoly != fAppliedPoly) {
                fAppliedPoly = wantPoly;
                if (vIx >= 0) fApplied[vIx] = wantPoly ? 1 : 0;
                if (wantPoly) {
                    const int m0 = int(trackValU8(0, elektron_par::kModel, 1));
                    const auto& spec = elektron::machineSpec(fKind, m0);
                    for (int t = 0; t < 6; ++t)
                        sendSysex(elektron::mmAssignMachine(uint8_t(t), spec.hwId, 1));
                    sendSysex(elektron::mmSetPolyMode(true));
                    fAppliedTrackModel[0] = m0;
                    fTrackFlushMask = 1u;
                } else {
                    sendSysex(elektron::mmSetPolyMode(false));
                    fTrackFlushMask = 0;
                    for (int t = 0; t < 6; ++t) {
                        const int mt = int(trackValU8(t, elektron_par::kModel, 0));
                        const auto& spec = elektron::machineSpec(fKind, mt);
                        sendSysex(elektron::mmAssignMachine(uint8_t(t), spec.hwId, 1));
                        fAppliedTrackModel[t] = mt;
                        if (mt > 0) fTrackFlushMask |= (1u << t);
                    }
                }
                fPostSwitchSettleFrames = uint32_t(std::max(2048.0, fConfiguredRate * 0.075));
            } else {
                const int nT = fAppliedPoly ? 1 : 6;
                for (int t = 0; t < nT; ++t) {
                    const int want = int(trackValU8(t, elektron_par::kModel, 0));
                    if (want != fAppliedTrackModel[t]) {
                        const auto& spec = elektron::machineSpec(fKind, want);
                        if (fAppliedPoly) {
                            for (int k = 0; k < 6; ++k)
                                sendSysex(elektron::mmAssignMachine(uint8_t(k), spec.hwId, 1));
                        } else {
                            sendSysex(elektron::mmAssignMachine(uint8_t(t), spec.hwId, 1));
                        }
                        fAppliedTrackModel[t] = want;
                        const int mIx = paramIndexForFwPar(elektron_par::encodeTrack(t, elektron_par::kModel));
                        if (mIx >= 0) fApplied[mIx] = want;
                        if (want > 0) {
                            fTrackFlushMask |= (1u << t);
                            fPostSwitchSettleFrames = uint32_t(std::max(2048.0, fConfiguredRate * 0.065));
                        }
                    }
                }
            }
        } else {
            const int modelIx = paramIndexForFwPar(elektron_par::kModel);
            const int wantModel = modelIx >= 0 ? int(std::lround(fValues[modelIx].load(std::memory_order_relaxed))) : 0;
            const int voiceIx = paramIndexForFwPar(elektron_par::kVoicing);
            const bool wantPoly = voiceIx >= 0 && fValues[voiceIx].load(std::memory_order_relaxed) >= 0.5f;

            if (wantModel != fAppliedModel || wantPoly != fAppliedPoly) {
                applyModelAndVoicing(wantModel, wantPoly);
                if (modelIx >= 0) fApplied[modelIx] = wantModel;
                if (voiceIx >= 0) fApplied[voiceIx] = wantPoly ? 1 : 0;
            }
        }
    }

    // Apply regular parameter edits once any post-switch settle window completes
    if (fPostSwitchSettleFrames == 0) {
        if (isMultiTrack()) {
            if (fTrackFlushMask != 0) {
                // Flush one pending track per block to keep ColdFire MIDI queue well below capacity
                for (int t = 0; t < numTracks(); ++t) {
                    if (fTrackFlushMask & (1u << t)) {
                        fTrackFlushMask &= ~(1u << t);
                        applyTrackParams(t);
                        break;
                    }
                }
            } else if (fParamsDirty.exchange(false, std::memory_order_acq_rel)) {
                for (uint32_t i = 0; i < fDef.numParams; ++i) {
                    const uint16_t fw = fDef.params[i].fwPar;
                    const uint16_t loc = elektron_par::localOf(fw);
                    if (loc == elektron_par::kModel || loc == elektron_par::kVoicing || loc == elektron_par::kKeyTrack)
                        continue;
                    const int trk = elektron_par::trackOf(fw);
                    if (trk >= 0 && fAppliedTrackModel[trk] <= 0) {
                        fApplied[i] = int(currentValU8(i));
                        continue;
                    }
                    const uint8_t v = currentValU8(i);
                    if (int(v) != fApplied[i]) {
                        fApplied[i] = int(v);
                        applySingleParam(fw, v);
                        fSilentFrames = 0;
                    }
                }
            }
        } else {
            if (fNeedsFullParamFlush) {
                applyAllParams();
                if (fFxGateNeedsRetrig)
                    triggerFxGateOpen();
            } else if (fParamsDirty.exchange(false, std::memory_order_acq_rel)) {
                for (uint32_t i = 0; i < fDef.numParams; ++i) {
                    const uint16_t fw = fDef.params[i].fwPar;
                    if (fw == elektron_par::kModel || fw == elektron_par::kVoicing || fw == elektron_par::kKeyTrack)
                        continue;
                    const uint8_t v = currentValU8(i);
                    if (int(v) != fApplied[i]) {
                        fApplied[i] = int(v);
                        applySingleParam(fw, v);
                        fSilentFrames = 0;
                    }
                }
            }
        }
        applyTempoIfChanged();
    }

    // Process in chunks of <= kMaxBlock frames
    uint32_t midiCursor = 0;
    uint32_t done = 0;
    const bool kt = noteFollowsPitch();
    const int synth0Ix = paramIndexForFwPar(elektron_par::kSynthBase);
    float outPeak = 0.0f;

    while (done < frames) {
        const uint32_t n = std::min<uint32_t>(kMaxBlock, frames - done);

        while (midiCursor < fMidiCount && fMidiQueue[midiCursor].offset < done + n) {
            const auto& ev = fMidiQueue[midiCursor++];
            const uint32_t rel = ev.offset >= done ? (ev.offset - done) : 0;
            fSilentFrames = 0;

            if (fKind == elektron::PluginKind::DrumAll) {
                if (ev.kind == MidiKind::NoteOn && ev.b > 0) {
                    sendShort(0x90, ev.a, ev.b, rel);
                } else if (ev.kind == MidiKind::NoteOff) {
                    sendShort(0x80, ev.a, 0, rel);
                }
            } else if (fKind == elektron::PluginKind::MonoAll) {
                const uint8_t ch = fAppliedPoly ? 0 : (ev.channel < 6 ? ev.channel : 0);
                if (ev.kind == MidiKind::NoteOn && ev.b > 0) {
                    sendShort(uint8_t(0x90 | ch), ev.a, ev.b, rel);
                    ++fActiveNotes;
                } else if (ev.kind == MidiKind::NoteOff || ev.kind == MidiKind::NoteOn) {
                    sendShort(uint8_t(0x80 | ch), ev.a, 0, rel);
                    if (fActiveNotes > 0) --fActiveNotes;
                } else if (ev.kind == MidiKind::Bend) {
                    const int v14 = std::clamp(ev.bend + 8192, 0, 16383);
                    sendShort(uint8_t(0xE0 | ch), uint8_t(v14 & 0x7F), uint8_t((v14 >> 7) & 0x7F), rel);
                } else if (ev.kind == MidiKind::Cc) {
                    if (ev.a == 1 || ev.a == 64 || ev.a == 120 || ev.a == 123) {
                        sendShort(uint8_t(0xB0 | ch), ev.a, ev.b, rel);
                        if (ev.a == 120 || ev.a == 123) fActiveNotes = 0;
                    }
                }
            } else if (!isMono()) {
                if (ev.kind == MidiKind::NoteOn && ev.b > 0) {
                    if (fKind == elektron::PluginKind::DrumFx) {
                        sendShort(0x90, 36, ev.b, rel);
                        sendShort(0x90, 37, ev.b, rel);
                    } else {
                        if (kt && synth0Ix >= 0) {
                            const int basePitch = int(currentValU8(uint32_t(synth0Ix)));
                            const int shifted = std::clamp(basePitch + (int(ev.a) - 60) * 2, 0, 127);
                            sendShort(0xB0, 16, uint8_t(shifted), rel);
                        }
                        sendShort(0x90, 36, ev.b, rel);
                    }
                } else if (ev.kind == MidiKind::NoteOff) {
                    sendShort(0x80, 36, 0, rel);
                    if (fKind == elektron::PluginKind::DrumFx)
                        sendShort(0x80, 37, 0, rel);
                }
            } else {
                if (ev.kind == MidiKind::NoteOn && ev.b > 0) {
                    sendShort(0x90, ev.a, ev.b, rel);
                    ++fActiveNotes;
                } else if (ev.kind == MidiKind::NoteOff || ev.kind == MidiKind::NoteOn) {
                    sendShort(0x80, ev.a, 0, rel);
                    if (fActiveNotes > 0) --fActiveNotes;
                } else if (ev.kind == MidiKind::Bend) {
                    const int v14 = std::clamp(ev.bend + 8192, 0, 16383);
                    sendShort(0xE0, uint8_t(v14 & 0x7F), uint8_t((v14 >> 7) & 0x7F), rel);
                } else if (ev.kind == MidiKind::Cc) {
                    if (ev.a == 1 || ev.a == 64 || ev.a == 120 || ev.a == 123) {
                        sendShort(0xB0, ev.a, ev.b, rel);
                        if (ev.a == 120 || ev.a == 123) fActiveNotes = 0;
                    }
                }
            }
        }

        if (inL && inR) {
            std::memcpy(fInL.data(), inL + done, n * sizeof(float));
            std::memcpy(fInR.data(), inR + done, n * sizeof(float));
        } else {
            std::memset(fInL.data(), 0, n * sizeof(float));
            std::memset(fInR.data(), 0, n * sizeof(float));
        }

        const synthLib::TAudioInputs ins{ fInL.data(), fInR.data(), nullptr, nullptr };
        synthLib::TAudioOutputs outsPtr{};
        for (size_t c = 0; c < 6; ++c) outsPtr[c] = fOut[c].data();

        fRuntime->plugin->process(ins, outsPtr, n, float(fAppliedTempo > 0 ? fAppliedTempo : 120.0), 0.0f, false);

        if ((++fMidiOutDrainTick & 15u) == 0) {
            static thread_local std::vector<synthLib::SMidiEvent> dummyOut;
            dummyOut.clear();
            fRuntime->plugin->getMidiOut(dummyOut);
        }

        if (numOut >= 6) {
            for (uint32_t c = 0; c < 6; ++c) {
                float* dst = outs[c];
                for (uint32_t i = 0; i < n; ++i) {
                    const float s = std::isfinite(fOut[c][i]) ? fOut[c][i] : 0.0f;
                    if (dst) dst[done + i] = s;
                    const float a = std::fabs(s);
                    if (a > outPeak) outPeak = a;
                }
            }
        } else {
            // 2-output mode (LV2 stereo / single-engine): fold CD & EF into Main AB for multi-track
            const bool fold = isMultiTrack();
            float* dstL = numOut > 0 ? outs[0] : nullptr;
            float* dstR = numOut > 1 ? outs[1] : nullptr;
            for (uint32_t i = 0; i < n; ++i) {
                float l = std::isfinite(fOut[0][i]) ? fOut[0][i] : 0.0f;
                float r = std::isfinite(fOut[1][i]) ? fOut[1][i] : 0.0f;
                if (fold) {
                    if (std::isfinite(fOut[2][i])) l += fOut[2][i];
                    if (std::isfinite(fOut[3][i])) r += fOut[3][i];
                    if (std::isfinite(fOut[4][i])) l += fOut[4][i];
                    if (std::isfinite(fOut[5][i])) r += fOut[5][i];
                }
                if (dstL) dstL[done + i] = l;
                if (dstR) dstR[done + i] = r;
                const float al = std::fabs(l), ar = std::fabs(r);
                if (al > outPeak) outPeak = al;
                if (ar > outPeak) outPeak = ar;
            }
        }

        if (fPostSwitchSettleFrames > 0) {
            fPostSwitchSettleFrames = (n >= fPostSwitchSettleFrames) ? 0 : (fPostSwitchSettleFrames - n);
        }
        done += n;
    }

    // Update Auto-Sleep silence tracker (1.5e-4f ~= -76.5 dBFS, safely above
    // the ~-93 dBFS fixed-point DSP idle floor while preserving audible reverb tails)
    const bool canSleep = (outPeak < 1.5e-4f) && (inPeak < 1e-4f) &&
                          (fMidiCount == 0) &&
                          (fPostSwitchSettleFrames == 0) &&
                          (!fNeedsFullParamFlush) &&
                          (fTrackFlushMask == 0) &&
                          (!isMono() || isFx() || fActiveNotes == 0);
    if (canSleep) {
        fSilentFrames += frames;
        const uint32_t sleepThreshold = uint32_t(std::max(16384.0, fConfiguredRate * 0.6));
        if (fSilentFrames >= sleepThreshold)
            fSleeping.store(true, std::memory_order_release);
    } else {
        fSilentFrames = 0;
    }

    fMidiCount = 0;
}

} // namespace maquina
