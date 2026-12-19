// EnsoniqHost.cpp - Headless Maquina host wrapper around the Ensoniq ASR-10 emulator.
// SPDX-License-Identifier: GPL-3.0-only

#include "EnsoniqHost.hpp"

#include "asr10.h"
#include "efe_disk.h"
#include "hfe_image.h"
#include "input_level.h"
#include "os_disk.h"
extern "C" {
#include "m68k.h"
}

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace maquina {
namespace ensoniq {

namespace {

// Process-wide lock & active owner for Musashi's global 68000 context.
std::mutex g_cpuMx;
EnsoniqHost* g_cpuOwner = nullptr;

std::string homeDir()
{
    if (const char* h = std::getenv("HOME"))
        return h;
    return {};
}

std::string lowerExt(const std::string& path)
{
    std::string ext = fs::u8path(path).extension().u8string();
    for (char& c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}

bool readFileBytes(const std::string& path, std::vector<uint8_t>& out)
{
    std::ifstream f(fs::u8path(path), std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}

bool writeFileAtomic(const std::string& path, const std::vector<uint8_t>& data)
{
    std::error_code ec;
    fs::path p = fs::u8path(path);
    fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!f.good()) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

std::vector<std::string> candidateRomDirs()
{
    std::vector<std::string> dirs;
    auto add = [&](const std::string& d) {
        if (!d.empty() && std::find(dirs.begin(), dirs.end(), d) == dirs.end())
            dirs.push_back(d);
    };

    if (const char* env = std::getenv("MAQUINA_ROM_DIR")) {
        if (*env) {
            add(env);
            add((fs::u8path(env) / "asr10").u8string());
        }
    }
    const std::string h = homeDir();
    if (!h.empty()) {
        add((fs::u8path(h) / ".local/share/maquina/roms").u8string());
        add((fs::u8path(h) / ".local/share/maquina/roms/asr10").u8string());
        add((fs::u8path(h) / ".local/share/Ensoniq/ASR10emu/roms").u8string());
    }
    // Zynthian / Raspberry Pi paths
    add("/zynthian/zynthian-my-data/files/Roms/maquina");
    add("/zynthian/zynthian-my-data/files/Samples/asr10/roms");
    add("/zynthian/zynthian-my-data/files/Samples/asr10");
    return dirs;
}

std::vector<std::string> candidateScsiDirs()
{
    std::vector<std::string> dirs;
    auto add = [&](const std::string& d) {
        if (!d.empty() && std::find(dirs.begin(), dirs.end(), d) == dirs.end())
            dirs.push_back(d);
    };
    if (const char* env = std::getenv("MAQUINA_ASR_SCSI_DIR")) {
        if (*env) add(env);
    }
    const std::string h = homeDir();
    if (!h.empty()) {
        add((fs::u8path(h) / ".local/share/maquina/asr10/scsi").u8string());
        add((fs::u8path(h) / ".local/share/Ensoniq/ASR10emu/scsi").u8string());
    }
    add("/zynthian/zynthian-my-data/files/Samples/asr10/scsi");
    return dirs;
}

} // namespace

std::string EnsoniqHost::defaultRomDir()
{
    if (const char* env = std::getenv("MAQUINA_ROM_DIR")) {
        if (*env) return env;
    }
    const std::string h = homeDir();
    if (!h.empty())
        return (fs::u8path(h) / ".local/share/maquina/roms").u8string();
    return "./roms";
}

std::string EnsoniqHost::defaultCacheDir()
{
    if (const char* xdg = std::getenv("XDG_CACHE_HOME")) {
        if (*xdg) return (fs::u8path(xdg) / "maquina/ensoniq").u8string();
    }
    const std::string h = homeDir();
    if (!h.empty())
        return (fs::u8path(h) / ".cache/maquina/ensoniq").u8string();
    return "/tmp/maquina-ensoniq-cache";
}

EnsoniqHost::EnsoniqHost()
{
    fCpuCtx.resize(m68k_context_size());
    fInScratch.reserve(4096 * 2);
}

EnsoniqHost::~EnsoniqHost()
{
    std::lock_guard<std::mutex> g(g_cpuMx);
    if (fMachine && fMachine->fdc.dirty && fFloppyPath != fOsDisk && fFloppyPath != fTempEfeDisk)
        fMachine->fdc.save();
    if (g_cpuOwner == this)
        g_cpuOwner = nullptr;
    fMachine.reset();
    g_machine = g_cpuOwner ? g_cpuOwner->fMachine.get() : nullptr;

    if (!fTempEfeDisk.empty()) {
        std::error_code ec;
        fs::remove(fs::u8path(fTempEfeDisk), ec);
    }
}

void EnsoniqHost::activateLocked()
{
    if (g_cpuOwner != this) {
        if (g_cpuOwner)
            m68k_get_context(g_cpuOwner->fCpuCtx.data());
        m68k_set_context(fCpuCtx.data());
        g_cpuOwner = this;
    }
    g_machine = fMachine.get();
}

void EnsoniqHost::attachScsiFolderLocked()
{
    if (!fMachine) return;
    for (int id = 0; id < 8; ++id)
        fMachine->scsi.dev[id].reset();

    std::error_code ec;
    for (const std::string& dir : candidateScsiDirs()) {
        if (fs::is_directory(fs::u8path(dir), ec)) {
            fMachine->scsi.attach_dir(dir);
            return;
        }
    }
}

bool EnsoniqHost::tryLoadCachedBootLocked(const std::string& cacheFile)
{
    std::vector<uint8_t> data;
    if (!readFileBytes(cacheFile, data))
        return false;
    std::string why;
    if (!fMachine->load_state(data, &why))
        return false;
    fMachine->out_rate = fSampleRate;
    fMachine->audio.clear();
    fMachine->audio_aux.clear();
    fMachine->audio_dig.clear();
    return true;
}

void EnsoniqHost::bootFreshAndCacheLocked(const std::string& cacheFile)
{
    if (!fOsDisk.empty()) {
        if (fMachine->fdc.load(fOsDisk))
            fFloppyPath = fOsDisk;
    }
    fMachine->reset();

    if (fOsDisk.empty()) {
        fStatusText = "No OS disk found (os353.img)";
        return;
    }

    // Fast-forward OS 3.53 boot (up to 22 emulated seconds; typically completes at ~16.5 s).
    const int64_t qtrSec = static_cast<int64_t>(fMachine->cpu_clock * 0.25);
    bool osReady = false;
    for (int step = 0; step < 88; ++step) {
        fMachine->run(qtrSec);
        fMachine->audio.clear();
        fMachine->audio_aux.clear();
        fMachine->audio_dig.clear();
        fMidiOut.clear();

        const std::string disp = fMachine->panel.text();
        if (disp.find("KEYBOARD TUNED") != std::string::npos ||
            fMachine->panel.ind3[11] != 0) { // STOP annunciator lit -> OS main loop running
            osReady = true;
        }
        if (osReady && step >= 64 && !fMachine->disk_busy() &&
            disp.find("KEYBOARD TUNED") == std::string::npos &&
            disp.find("LOADING") == std::string::npos) {
            break;
        }
    }

    // Save compressed ready-to-play snapshot for instant future startup.
    if (osReady && !cacheFile.empty()) {
        const auto snap = fMachine->save_state();
        if (!snap.empty())
            writeFileAtomic(cacheFile, snap);
    }
    fStatusText = osReady ? "OS 3.53 ready" : "ASR-10 booted";
}

bool EnsoniqHost::boot(double sampleRate)
{
    std::lock_guard<std::mutex> g(g_cpuMx);
    fSampleRate = sampleRate > 1000.0 ? sampleRate : 48000.0;

    if (g_cpuOwner && g_cpuOwner != this)
        m68k_get_context(g_cpuOwner->fCpuCtx.data());

    fMachine = std::make_unique<Asr10>();
    g_cpuOwner = this;
    fMachine->set_ram_mb(16);
    fMachine->panel.rack = true;
    fMachine->out_rate = fSampleRate;
    fMachine->analog[Asr10::AN_VOLUME] = 980;
    fMachine->analog[Asr10::AN_DATA] = 512;
    fMachine->input_gain.store(input_level_gain(INPUT_LEVEL_0DB), std::memory_order_relaxed);
    fMachine->midi_out = [this](uint8_t b) { fMidiOut.push_back(b); };

    const auto dirs = candidateRomDirs();
    fRomDir.clear();
    for (const auto& d : dirs) {
        if (fMachine->load_rom_dir(d)) {
            fRomDir = d;
            break;
        }
    }
    if (fRomDir.empty()) {
        fErrorText = "ASR-10 ROMs not found in " + defaultRomDir() +
                     " (need asr-648c-lo-1.5b.bin + asr-65e0-hi-1.5b.bin)";
        fBooted.store(false, std::memory_order_relaxed);
        updateSnapshotLocked(0.0f, 0.0f);
        return false;
    }

    fOsDisk.clear();
    for (const auto& d : dirs) {
        std::string found = find_os_disk(d);
        if (!found.empty()) {
            fOsDisk = found;
            break;
        }
    }

    attachScsiFolderLocked();

    // Always initialize Musashi (cycle tables, callbacks, memory map) before any state load.
    fMachine->reset();

#if defined(__aarch64__)
    const char* kCacheName = "asr10_booted_v1_aarch64.state";
#elif defined(__x86_64__)
    const char* kCacheName = "asr10_booted_v1_x86_64.state";
#else
    const char* kCacheName = "asr10_booted_v1.state";
#endif
    fCacheFile = (fs::u8path(defaultCacheDir()) / kCacheName).u8string();
    if (!fOsDisk.empty() && tryLoadCachedBootLocked(fCacheFile)) {
        // Keep OS disk mounted so user sees it or can swap freely.
        if (fMachine->fdc.load(fOsDisk))
            fFloppyPath = fOsDisk;
        fStatusText = "OS 3.53 ready (cached)";
    } else {
        bootFreshAndCacheLocked(fCacheFile);
    }

    fMachine->fx_enabled = !fFxBypass.load(std::memory_order_relaxed);
    fErrorText.clear();
    {   // Map the state-save buffer now (boot is not on the audio path), so the first state
        // save in a session does not fault in ~17 MB of fresh pages while holding the CPU lock.
        std::lock_guard<std::mutex> st(fStateMx);
        fStateRaw.assign(fMachine->ram.size() + (4u << 20), 0);
        fStateRaw.clear();
    }
    fBooted.store(true, std::memory_order_relaxed);
    fSleeping.store(false, std::memory_order_relaxed);
    fSilentFrames = 0;
    fLastActivityFrames = fTotalFrames;

    // Save initialized CPU context immediately for clean multi-instance handoff.
    m68k_get_context(fCpuCtx.data());
    updateSnapshotLocked(0.0f, 0.0f);
    return true;
}

void EnsoniqHost::setSampleRate(double rate)
{
    std::lock_guard<std::mutex> g(g_cpuMx);
    fSampleRate = rate > 1000.0 ? rate : 48000.0;
    if (fMachine) {
        fMachine->out_rate = fSampleRate;
        fMachine->audio.clear();
        fMachine->audio_aux.clear();
        fMachine->audio_dig.clear();
    }
}

void EnsoniqHost::wakeUpLocked()
{
    fSilentFrames = 0;
    fLastActivityFrames = fTotalFrames;
    fSleeping.store(false, std::memory_order_relaxed);
}

void EnsoniqHost::drainCommandsLocked()
{
    std::vector<std::function<void()>> todo;
    {
        std::lock_guard<std::mutex> cg(fCmdMx);
        if (fCmds.empty()) return;
        todo.swap(fCmds);
    }
    wakeUpLocked();
    for (auto& fn : todo)
        fn();
}

void EnsoniqHost::ensureFramesLocked(size_t frames)
{
    for (int guard = 0; fMachine->audio.size() / 2 < frames && guard < 10000; ++guard) {
        const size_t have = fMachine->audio.size() / 2;
        const double clocks = static_cast<double>(frames - have) * fMachine->cpu_clock / fSampleRate;
        fMachine->run(static_cast<int64_t>(clocks) + 64);
    }
}

void EnsoniqHost::process(float* const* out, int numOutputs,
                          const float* inL, const float* inR,
                          uint32_t frames,
                          const MidiEvent* midi, uint32_t midiCount,
                          bool auxSplit)
{
    auto zeroOutputs = [&]() {
        for (int c = 0; c < numOutputs; ++c) {
            if (out[c])
                std::memset(out[c], 0, sizeof(float) * frames);
        }
    };

    if (frames == 0) return;

    std::lock_guard<std::mutex> g(g_cpuMx);
    if (!fBooted.load(std::memory_order_relaxed) || !fMachine) {
        zeroOutputs();
        return;
    }

    fTotalFrames += frames;
    activateLocked();
    drainCommandsLocked();

    // Check incoming audio level for wake-up and feed sampling input.
    float inPeak = 0.0f;
    if (inL && inR) {
        if (fInScratch.size() < static_cast<size_t>(frames) * 2)
            fInScratch.resize(static_cast<size_t>(frames) * 2);
        for (uint32_t i = 0; i < frames; ++i) {
            const float l = inL[i], r = inR[i];
            fInScratch[2 * i] = l;
            fInScratch[2 * i + 1] = r;
            const float a = std::max(std::fabs(l), std::fabs(r));
            if (a > inPeak) inPeak = a;
        }
        if (inPeak > 1e-4f)
            wakeUpLocked();
    }

    if (midiCount > 0 || !fReleases.empty() || fMachine->panel.any_held() ||
        fMachine->disk_busy() || fMachine->seq_running()) {
        wakeUpLocked();
    }

    // Smart Auto-Sleep: if completely idle & silent for > 2.0 s, bypass CPU emulation.
    const int64_t sleepThreshold = static_cast<int64_t>(fSampleRate * 2.0);
    if (fAutoSleep.load(std::memory_order_relaxed) &&
        fSilentFrames >= sleepThreshold &&
        (fTotalFrames - fLastActivityFrames) >= sleepThreshold) {
        if (!fSleeping.load(std::memory_order_relaxed)) {
            fSleeping.store(true, std::memory_order_relaxed);
            updateSnapshotLocked(0.0f, 0.0f);
        }
        zeroOutputs();
        return;
    }

    if (inL && inR) {
        fMachine->feed_input(fInScratch.data(), frames, fSampleRate);
    }

    // Handle timed momentary button releases.
    for (auto it = fReleases.begin(); it != fReleases.end();) {
        it->framesLeft -= static_cast<int64_t>(frames);
        if (it->framesLeft <= 0) {
            if (it->code == Btn::kAudioA || it->code == Btn::kAudioB)
                fMachine->audio_button[it->code - Btn::kAudioA] = false;
            else
                fMachine->panel.button(it->code, false);
            it = fReleases.erase(it);
        } else {
            ++it;
        }
    }

    // Configure Main vs Split AUX routing (only split if host actually has 8 outputs).
    const bool split = auxSplit && numOutputs >= 8;
    const bool sepBefore = fMachine->aux_separate();
    for (int i = 0; i < 3; ++i)
        fMachine->aux_to_main[i] = !split;
    if (fMachine->aux_separate() != sepBefore)
        fMachine->audio_aux.assign((fMachine->audio.size() / 2) * 6, 0.0f);

    // Feed sample-accurate MIDI into DUART channel A.
    for (uint32_t e = 0; e < midiCount; ++e) {
        const uint32_t off = std::min(midi[e].frame, frames);
        ensureFramesLocked(off);
        for (uint8_t k = 0; k < midi[e].size; ++k)
            fMachine->midi_in(midi[e].data[k]);
    }
    ensureFramesLocked(frames);

    // Copy rendered Main L/R and optional AUX 1-3 L/R.
    float outPeakL = 0.0f, outPeakR = 0.0f;
    const float* a = fMachine->audio.data();
    for (uint32_t i = 0; i < frames; ++i) {
        const float l = a[2 * i];
        const float r = a[2 * i + 1];
        if (numOutputs > 0 && out[0]) out[0][i] = l;
        if (numOutputs > 1 && out[1]) out[1][i] = r;
        const float al = std::fabs(l), ar = std::fabs(r);
        if (al > outPeakL) outPeakL = al;
        if (ar > outPeakR) outPeakR = ar;
    }

    const bool sep = fMachine->aux_separate() && fMachine->audio_aux.size() >= static_cast<size_t>(frames) * 6;
    for (int c = 2; c < numOutputs && c < 8; ++c) {
        if (!out[c]) continue;
        if (sep) {
            const float* x = fMachine->audio_aux.data();
            for (uint32_t i = 0; i < frames; ++i) {
                const float v = x[6 * i + (c - 2)];
                out[c][i] = v;
                const float av = std::fabs(v);
                if ((c & 1) == 0 && av > outPeakL) outPeakL = av;
                if ((c & 1) != 0 && av > outPeakR) outPeakR = av;
            }
        } else {
            std::memset(out[c], 0, sizeof(float) * frames);
        }
    }

    fMachine->audio.erase(fMachine->audio.begin(), fMachine->audio.begin() + static_cast<ptrdiff_t>(frames) * 2);
    if (sep)
        fMachine->audio_aux.erase(fMachine->audio_aux.begin(), fMachine->audio_aux.begin() + static_cast<ptrdiff_t>(frames) * 6);
    else
        fMachine->audio_aux.clear();
    fMachine->audio_dig.clear();

    // Fast disk loading: run ahead within ~35% of the block's wall-clock budget while loading/saving.
    const bool fast = fFastDisk.load(std::memory_order_relaxed) && fMachine->disk_busy();
    if (fast || fTurboPrev) {
        for (int c = 0; c < numOutputs; ++c) {
            if (!out[c]) continue;
            for (uint32_t i = 0; i < frames; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(frames);
                out[c][i] *= fast ? (fTurboPrev ? 0.0f : 1.0f - t) : t;
            }
        }
    }
    if (fast) {
        using clk = std::chrono::steady_clock;
        const auto t0 = clk::now();
        const double budget = 0.35 * static_cast<double>(frames) / fSampleRate;
        const int64_t step = static_cast<int64_t>(fMachine->cpu_clock / 1000.0);
        while (fMachine->disk_busy() && std::chrono::duration<double>(clk::now() - t0).count() < budget) {
            fMachine->run(step);
            fMachine->audio.clear();
            fMachine->audio_aux.clear();
            fMachine->audio_dig.clear();
        }
        fMachine->audio.clear();
        fMachine->audio_aux.clear();
        fMachine->audio_dig.clear();
    }
    fTurboPrev = fast;

    // Auto-select newly loaded instrument track once "FILE LOADED" completes so MIDI plays immediately.
    if (fPendingAutoSelectTrack >= 0 && !fMachine->disk_busy() &&
        std::memcmp(fMachine->panel.disp, "FILE LOADED", 11) == 0) {
        const int t = fPendingAutoSelectTrack;
        fPendingAutoSelectTrack = -1;
        if (fMachine->panel.ind[t] != 0 && fMachine->panel.ind[8 + t] == 0) {
            const int code = Btn::kTrack[t];
            fMachine->panel.button(code, true);
            const int64_t holdFrames = static_cast<int64_t>(fSampleRate * 0.09);
            fReleases.push_back({ code, holdFrames });
            wakeUpLocked();
        }
    }

    // Track output silence for Smart Auto-Sleep.
    if (std::max(outPeakL, outPeakR) > 1e-5f)
        fSilentFrames = 0;
    else
        fSilentFrames += frames;

    // SCSI activity LED decay.
    if (fMachine->scsi.activity != fLastScsiAct) {
        fLastScsiAct = fMachine->scsi.activity;
        fScsiBlinkFrames = static_cast<int>(fSampleRate * 0.15);
    } else if (fScsiBlinkFrames > 0) {
        fScsiBlinkFrames = std::max(0, fScsiBlinkFrames - static_cast<int>(frames));
    }

    updateSnapshotLocked(outPeakL, outPeakR);
}

void EnsoniqHost::takeMidiOut(std::vector<uint8_t>& outBytes)
{
    outBytes.swap(fMidiOut);
    fMidiOut.clear();
}

void EnsoniqHost::updateSnapshotLocked(float outPeakL, float outPeakR)
{
    std::unique_lock<std::mutex> lk(fSnapMx, std::try_to_lock);
    if (!lk.owns_lock())
        return;

    fSnap.booted = fBooted.load(std::memory_order_relaxed);
    fSnap.sleeping = fSleeping.load(std::memory_order_relaxed);
    fSnap.floppyPath = fFloppyPath;
    fSnap.statusText = fStatusText;
    fSnap.errorText = fErrorText;
    fSnap.outPeakL = std::max(outPeakL, fSnap.outPeakL * 0.85f);
    fSnap.outPeakR = std::max(outPeakR, fSnap.outPeakR * 0.85f);

    if (!fMachine) return;

    std::memcpy(fSnap.disp, fMachine->panel.disp, 22);
    fSnap.disp[22] = '\0';
    std::memcpy(fSnap.attr, fMachine->panel.attr, 22);
    std::memcpy(fSnap.ind, fMachine->panel.ind, 16);
    std::memcpy(fSnap.ind2, fMachine->panel.ind2, 16);
    std::memcpy(fSnap.ind3, fMachine->panel.ind3, 16);
    for (int i = 0; i < 4; ++i)
        fSnap.audioLed[i] = fMachine->audio_led(i);
    fSnap.patchSelect[0] = fMachine->patch_button[0];
    fSnap.patchSelect[1] = fMachine->patch_button[1];
    fSnap.diskInserted = fMachine->fdc.has_disk();
    fSnap.driveBusy = fMachine->fdc.motor;
    fSnap.scsiBusy = fScsiBlinkFrames > 0;
    fSnap.meter = fMachine->panel.meter;
    fSnap.meterOn = fMachine->panel.meter_on;
    fSnap.inPeakL = fMachine->in_peak_ch[0];
    fSnap.inPeakR = fMachine->in_peak_ch[1];
    fMachine->in_peak_ch[0] *= 0.85f;
    fMachine->in_peak_ch[1] *= 0.85f;
    fSnap.panelUpdates = fMachine->panel.updates;
}

AsrSnapshot EnsoniqHost::snapshot()
{
    std::lock_guard<std::mutex> lk(fSnapMx);
    return fSnap;
}

// ------------------------------------------------------------------ Controls

void EnsoniqHost::setVolume(float norm01)
{
    const uint16_t v = static_cast<uint16_t>(std::clamp(norm01, 0.0f, 1.0f) * 1000.0f + 0.5f);
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, v]() {
        if (fMachine) fMachine->analog[Asr10::AN_VOLUME] = v;
    });
}

void EnsoniqHost::setInputLevel(float norm01)
{
    const float gain = input_level_gain(std::clamp(norm01, 0.0f, 1.0f));
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, gain]() {
        if (fMachine) fMachine->input_gain.store(gain, std::memory_order_relaxed);
    });
}

void EnsoniqHost::setDataEntry(float norm01)
{
    const uint16_t v = static_cast<uint16_t>(std::clamp(norm01, 0.0f, 1.0f) * 1023.0f + 0.5f);
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, v]() {
        if (fMachine) fMachine->analog[Asr10::AN_DATA] = v;
    });
}

void EnsoniqHost::setPatchSelect(int mode0to3)
{
    const int m = std::clamp(mode0to3, 0, 3);
    const bool left = (m == 1 || m == 3);
    const bool right = (m == 2 || m == 3);
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, left, right]() {
        if (fMachine) {
            fMachine->set_patch_select(0, left);
            fMachine->set_patch_select(1, right);
        }
    });
}

void EnsoniqHost::setFxBypass(bool bypassed)
{
    fFxBypass.store(bypassed, std::memory_order_relaxed);
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, bypassed]() {
        if (fMachine) fMachine->fx_enabled = !bypassed;
    });
}

void EnsoniqHost::setFastDisk(bool enabled)
{
    fFastDisk.store(enabled, std::memory_order_relaxed);
}

void EnsoniqHost::setAutoSleep(bool enabled)
{
    fAutoSleep.store(enabled, std::memory_order_relaxed);
    if (!enabled)
        fSleeping.store(false, std::memory_order_relaxed);
}

void EnsoniqHost::button(int code, bool down)
{
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, code, down]() {
        if (!fMachine) return;
        if (down && std::memcmp(fMachine->panel.disp, "PICK INSTRUMENT", 15) == 0) {
            for (int t = 0; t < 8; ++t) {
                if (Btn::kTrack[t] == code) {
                    fPendingAutoSelectTrack = t;
                    break;
                }
            }
        }
        if (code == Btn::kAudioA || code == Btn::kAudioB)
            fMachine->audio_button[code - Btn::kAudioA] = down;
        else if (code >= 0 && code < 64)
            fMachine->panel.button(code, down);
    });
}

void EnsoniqHost::tapButton(int code)
{
    std::lock_guard<std::mutex> cg(fCmdMx);
    fCmds.push_back([this, code]() {
        if (!fMachine) return;
        if (std::memcmp(fMachine->panel.disp, "PICK INSTRUMENT", 15) == 0) {
            for (int t = 0; t < 8; ++t) {
                if (Btn::kTrack[t] == code) {
                    fPendingAutoSelectTrack = t;
                    break;
                }
            }
        }
        if (code == Btn::kAudioA || code == Btn::kAudioB)
            fMachine->audio_button[code - Btn::kAudioA] = true;
        else if (code >= 0 && code < 64)
            fMachine->panel.button(code, true);
        // Hold for ~90 ms so the 68000 OS scan reliably catches the press.
        const int64_t holdFrames = static_cast<int64_t>(fSampleRate * 0.09);
        for (auto& r : fReleases) {
            if (r.code == code) {
                r.framesLeft = holdFrames;
                return;
            }
        }
        fReleases.push_back({ code, holdFrames });
    });
}

void EnsoniqHost::selectTrack(int track1to8)
{
    const int idx = std::clamp(track1to8, 1, 8) - 1;
    tapButton(Btn::kTrack[idx]);
}

void EnsoniqHost::powerReset(bool coldBoot)
{
    std::lock_guard<std::mutex> g(g_cpuMx);
    if (!fMachine || !fBooted.load(std::memory_order_relaxed)) return;
    activateLocked();
    fReleases.clear();
    fPendingAutoSelectTrack = -1;
    if (!coldBoot && !fCacheFile.empty() && tryLoadCachedBootLocked(fCacheFile)) {
        if (!fOsDisk.empty() && fMachine->fdc.load(fOsDisk))
            fFloppyPath = fOsDisk;
        fStatusText = "Reset (cached OS 3.53)";
    } else {
        bootFreshAndCacheLocked(fCacheFile);
    }
    fMachine->fx_enabled = !fFxBypass.load(std::memory_order_relaxed);
    wakeUpLocked();
    updateSnapshotLocked(0.0f, 0.0f);
}

void EnsoniqHost::loadFile(const std::string& path)
{
    if (path.empty()) return;
    std::lock_guard<std::mutex> g(g_cpuMx);
    if (!fMachine || !fBooted.load(std::memory_order_relaxed)) return;
    activateLocked();
    wakeUpLocked();

    const std::string ext = lowerExt(path);
    const std::string fname = fs::u8path(path).filename().u8string();

    if (ext == ".asrstate" || ext == ".state") {
        std::vector<uint8_t> data;
        std::string why;
        if (readFileBytes(path, data) && fMachine->load_state(data, &why)) {
            fMachine->out_rate = fSampleRate;
            fMachine->audio.clear();
            fMachine->audio_aux.clear();
            fMachine->audio_dig.clear();
            fStatusText = "State loaded: " + fname;
        } else {
            fStatusText = "State load failed: " + (why.empty() ? fname : why);
        }
        updateSnapshotLocked(0.0f, 0.0f);
        return;
    }

    if (ext == ".efe" || ext == ".efa" || efe::is_single_file(path)) {
        std::string diskPath, label, err;
        if (efe::too_big_for_floppy({ path }, true)) {
            err = efe::make_scsi_disk_file({ path }, true, "maquina_asr_", diskPath, label);
            if (err.empty()) {
                fMachine->scsi.attach(0, diskPath, ScsiDevice::HD);
                fStatusText = "Mounted on SCSI ID 0: " + fname;
            } else {
                fStatusText = "EFE error: " + err;
            }
        } else {
            err = efe::make_disk_file({ path }, true, "maquina_asr_", diskPath, label);
            if (err.empty() && fMachine->insert_disk(diskPath)) {
                if (!fTempEfeDisk.empty() && fTempEfeDisk != diskPath) {
                    std::error_code ec;
                    fs::remove(fs::u8path(fTempEfeDisk), ec);
                }
                fTempEfeDisk = diskPath;
                fFloppyPath = path;
                fStatusText = "Floppy (EFE): " + fname;
            } else {
                fStatusText = "EFE error: " + (err.empty() ? fname : err);
            }
        }
        updateSnapshotLocked(0.0f, 0.0f);
        return;
    }

    // Large images (> 2 MB, non-HFE) or .iso/.bin -> attach as SCSI drive/CD-ROM.
    std::error_code ec;
    const auto sz = fs::file_size(fs::u8path(path), ec);
    if (!ec && (ext == ".iso" || ext == ".bin" || (sz > 2u * 1024u * 1024u && ext != ".hfe"))) {
        const auto kind = (ext == ".iso" || ext == ".bin") ? ScsiDevice::CD : ScsiDevice::HD;
        const int id = (kind == ScsiDevice::CD) ? 5 : 0;
        if (fMachine->scsi.attach(id, path, kind)) {
            fStatusText = "SCSI ID " + std::to_string(id) + ": " + fname;
        } else {
            fStatusText = "SCSI mount failed: " + fname;
        }
        updateSnapshotLocked(0.0f, 0.0f);
        return;
    }

    // Standard floppy image (.img / .ede / .eda / .hfe)
    if (fMachine->insert_disk(path)) {
        fFloppyPath = path;
        fStatusText = "Floppy: " + fname;
    } else {
        fStatusText = "Cannot load disk: " + fname;
    }
    updateSnapshotLocked(0.0f, 0.0f);
}

void EnsoniqHost::ejectDisk()
{
    std::lock_guard<std::mutex> g(g_cpuMx);
    if (!fMachine) return;
    activateLocked();
    if (fMachine->fdc.dirty && fFloppyPath != fOsDisk && fFloppyPath != fTempEfeDisk)
        fMachine->fdc.save();
    fMachine->eject_disk();
    fFloppyPath.clear();
    fStatusText = "Floppy ejected";
    updateSnapshotLocked(0.0f, 0.0f);
}

void EnsoniqHost::saveFloppy()
{
    std::lock_guard<std::mutex> g(g_cpuMx);
    if (!fMachine) return;
    if (fMachine->fdc.dirty && fFloppyPath != fOsDisk && fFloppyPath != fTempEfeDisk)
        fMachine->fdc.save();
}

std::string EnsoniqHost::currentDiskPath() const
{
    std::lock_guard<std::mutex> lk(fSnapMx);
    return fSnap.floppyPath;
}

std::vector<uint8_t> EnsoniqHost::saveMachineState()
{
    // Only the copy of the machine needs the CPU lock (the audio thread waits for it);
    // the packing runs without it, so a host's state save no longer stalls audio blocks.
    // The raw copy goes into a buffer kept between saves, so the copy under the lock
    // does not have to map fresh memory pages (that was most of its time).
    std::lock_guard<std::mutex> st(fStateMx);
    {
        std::lock_guard<std::mutex> g(g_cpuMx);
        if (!fMachine || !fBooted.load(std::memory_order_relaxed))
            return {};
        activateLocked();
        fMachine->save_state_raw(fStateRaw);
    }
    return Asr10::pack_state(fStateRaw);
}

bool EnsoniqHost::loadMachineState(const std::vector<uint8_t>& data)
{
    if (data.empty()) return false;
    std::lock_guard<std::mutex> g(g_cpuMx);
    if (!fMachine || !fBooted.load(std::memory_order_relaxed))
        return false;
    activateLocked();
    std::string why;
    if (!fMachine->load_state(data, &why)) {
        fStatusText = "State restore failed: " + why;
        updateSnapshotLocked(0.0f, 0.0f);
        return false;
    }
    fMachine->out_rate = fSampleRate;
    fMachine->audio.clear();
    fMachine->audio_aux.clear();
    fMachine->audio_dig.clear();
    fMachine->fx_enabled = !fFxBypass.load(std::memory_order_relaxed);
    wakeUpLocked();
    fStatusText = "Project state restored";
    updateSnapshotLocked(0.0f, 0.0f);
    return true;
}

// ------------------------------------------------------------------ Base64

std::string EnsoniqHost::base64Encode(const std::vector<uint8_t>& in)
{
    static constexpr char kTab[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < in.size()) {
        const uint32_t v = (static_cast<uint32_t>(in[i]) << 16) |
                           (static_cast<uint32_t>(in[i + 1]) << 8) |
                           static_cast<uint32_t>(in[i + 2]);
        out.push_back(kTab[(v >> 18) & 63]);
        out.push_back(kTab[(v >> 12) & 63]);
        out.push_back(kTab[(v >> 6) & 63]);
        out.push_back(kTab[v & 63]);
        i += 3;
    }
    if (i < in.size()) {
        const uint32_t v = (static_cast<uint32_t>(in[i]) << 16) |
                           (i + 1 < in.size() ? (static_cast<uint32_t>(in[i + 1]) << 8) : 0u);
        out.push_back(kTab[(v >> 18) & 63]);
        out.push_back(kTab[(v >> 12) & 63]);
        out.push_back(i + 1 < in.size() ? kTab[(v >> 6) & 63] : '=');
        out.push_back('=');
    }
    return out;
}

std::vector<uint8_t> EnsoniqHost::base64Decode(const std::string& in)
{
    static const int8_t kDec[128] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1,-1,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1
    };
    std::vector<uint8_t> out;
    out.reserve((in.size() * 3) / 4);
    uint32_t acc = 0;
    int bits = 0;
    for (unsigned char c : in) {
        if (c == '=') break;
        if (c >= 128) continue;
        const int8_t v = kDec[c];
        if (v < 0) continue;
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((acc >> bits) & 0xff));
        }
    }
    return out;
}

} // namespace ensoniq
} // namespace maquina
