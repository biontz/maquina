// EnsoniqHost.hpp - Headless Maquina host wrapper around the Ensoniq ASR-10 emulator.
// Manages ROM/OS discovery, cached pre-booted OS snapshot, Musashi multi-instance
// context switching, floppy/.efe/.efa/SCSI loading, full machine state persistence,
// and Smart Auto-Sleep for desktop DAWs and Raspberry Pi / Zynthian.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class Asr10;

namespace maquina {
namespace ensoniq {

// Panel button indices matching Ensoniq ASR-10 hardware / RackUI.
namespace Btn {
constexpr int kEnv1      = 13;
constexpr int kEnv2      = 18;
constexpr int kEnv3      = 19;
constexpr int kPitch     = 24;
constexpr int kFilter    = 25;
constexpr int kAmp       = 30;
constexpr int kLfo       = 31;
constexpr int kWave      = 36;
constexpr int kLayer     = 37;
constexpr int kSample    = 32;
constexpr int kTrack0    = 12;
constexpr int kFxSelect  = 7;

constexpr int kAudioA    = 40; // 68302 PB5
constexpr int kAudioB    = 41; // 68302 PB6

constexpr int kLoad      = 26;
constexpr int kCommand   = 6;
constexpr int kEdit      = 5;
constexpr int kInst      = 15;
constexpr int kSeqSong   = 21;
constexpr int kSysMidi   = 27;
constexpr int kEffects   = 9;

constexpr int kTrack[8]  = { 2, 8, 14, 20, 4, 34, 28, 22 };

constexpr int kRecord    = 3;
constexpr int kStop      = 23;
constexpr int kPlay      = 29;
constexpr int kUp        = 10;
constexpr int kLeft      = 16;
constexpr int kDown      = 11;
constexpr int kRight     = 17;
constexpr int kCancel    = 33;
constexpr int kEnter     = 35;
} // namespace Btn

struct MidiEvent {
    uint32_t frame;
    uint8_t data[3];
    uint8_t size;
};

// Lightweight display & hardware status snapshot read by the UI thread.
struct AsrSnapshot {
    char disp[23] = "                      "; // 22 chars + NUL
    uint8_t attr[22] = {};                    // bit0 underline, bit1 cursor, bit2 blink, bit3 mark
    uint8_t ind[16] = {};                     // 0..7 red loaded, 8..15 yellow selected
    uint8_t ind2[16] = {};                    // left annunciators
    uint8_t ind3[16] = {};                    // right annunciators
    bool audioLed[4] = {};                    // 0/1 Sel A/B, 2/3 Mon A/B
    bool patchSelect[2] = {};                 // L/R patch select state
    bool diskInserted = false;
    bool driveBusy = false;
    bool scsiBusy = false;
    bool booted = false;
    bool sleeping = false;
    int meter = 0;
    bool meterOn = false;
    float inPeakL = 0.0f;
    float inPeakR = 0.0f;
    float outPeakL = 0.0f;
    float outPeakR = 0.0f;
    uint64_t panelUpdates = 0;
    std::string floppyPath;
    std::string statusText;
    std::string errorText;
};

class EnsoniqHost {
public:
    EnsoniqHost();
    ~EnsoniqHost();

    EnsoniqHost(const EnsoniqHost&) = delete;
    EnsoniqHost& operator=(const EnsoniqHost&) = delete;

    // Boot (or restore from cached pre-booted OS snapshot). Safe to call once in constructor.
    bool boot(double sampleRate);
    bool isBooted() const noexcept { return fBooted.load(std::memory_order_relaxed); }
    bool isSleeping() const noexcept { return fSleeping.load(std::memory_order_relaxed); }

    void setSampleRate(double rate);

    // Process one audio block.
    // out[0..7] = Main L/R, AUX1 L/R, AUX2 L/R, AUX3 L/R (any may be nullptr; outs 2..7 optional).
    // inL/inR = stereo sampling / live FX input (may be nullptr).
    void process(float* const* out, int numOutputs,
                 const float* inL, const float* inR,
                 uint32_t frames,
                 const MidiEvent* midi, uint32_t midiCount,
                 bool auxSplit);

    // Drain MIDI bytes transmitted by the ASR-10 during the last process() call.
    void takeMidiOut(std::vector<uint8_t>& outBytes);

    // Thread-safe controls (queued for audio thread, or applied immediately if not processing).
    void setVolume(float norm01);            // 0..1 -> AN_VOLUME (0..1000)
    void setInputLevel(float norm01);        // 0..1 (2/3 = 0 dB, 1 = +18 dB)
    void setDataEntry(float norm01);         // 0..1 -> AN_DATA (0..1023)
    void setPatchSelect(int mode0to3);       // 0=OO, 1=XO, 2=OX, 3=XX
    void setFxBypass(bool bypassed);
    void setFastDisk(bool enabled);
    void setAutoSleep(bool enabled);

    void button(int code, bool down);        // press/release panel button (or AUDIO_A/B)
    void tapButton(int code);                // schedule short press + release (~90 ms emulated)
    void selectTrack(int track1to8);         // tap Track 1..8 button
    void powerReset(bool coldBoot = false);

    // Load a floppy image (.img/.ede/.eda/.hfe), Ensoniq file (.efe/.efa), or saved state (.asrstate/.state).
    void loadFile(const std::string& path);
    void ejectDisk();
    void saveFloppy();

    std::string currentDiskPath() const;

    // Full machine state persistence (compressed Asr10::save_state).
    std::vector<uint8_t> saveMachineState();
    bool loadMachineState(const std::vector<uint8_t>& data);

    // Base64 helpers for DPF string states.
    static std::string base64Encode(const std::vector<uint8_t>& in);
    static std::vector<uint8_t> base64Decode(const std::string& in);

    // Thread-safe snapshot for the UI.
    AsrSnapshot snapshot();

    // Directory helpers.
    static std::string defaultRomDir();
    static std::string defaultCacheDir();

private:
    void activateLocked();                   // caller must hold g_mx
    void drainCommandsLocked();              // caller must hold g_mx, machine active
    void ensureFramesLocked(size_t frames);  // caller must hold g_mx, machine active
    void attachScsiFolderLocked();           // caller must hold g_mx, machine active
    bool tryLoadCachedBootLocked(const std::string& cacheFile);
    void bootFreshAndCacheLocked(const std::string& cacheFile);
    void updateSnapshotLocked(float outPeakL, float outPeakR);
    void wakeUpLocked();

    std::unique_ptr<Asr10> fMachine;
    std::vector<unsigned char> fCpuCtx;
    std::mutex fStateMx;                     // one state save at a time (owns fStateRaw)
    std::vector<uint8_t> fStateRaw;          // reused raw copy of the machine for state saves

    double fSampleRate = 48000.0;
    std::atomic<bool> fBooted{false};
    std::atomic<bool> fSleeping{false};
    std::atomic<bool> fFastDisk{true};
    std::atomic<bool> fAutoSleep{true};
    std::atomic<bool> fFxBypass{false};

    std::string fRomDir;
    std::string fOsDisk;
    std::string fCacheFile;
    std::string fFloppyPath;
    std::string fTempEfeDisk;
    std::string fStatusText;
    std::string fErrorText;

    // Auto-released button taps (remaining frames until release).
    struct PendingRelease {
        int code;
        int64_t framesLeft;
    };
    std::vector<PendingRelease> fReleases;

    // Command queue (UI / host threads -> audio thread).
    std::mutex fCmdMx;
    std::vector<std::function<void()>> fCmds;

    // MIDI Out buffer filled inside process().
    std::vector<uint8_t> fMidiOut;

    // Scratch interleaved input buffer (pre-allocated, no RT allocs).
    std::vector<float> fInScratch;

    // Smart Auto-Sleep & fast-disk tracking.
    int64_t fSilentFrames = 0;
    int64_t fLastActivityFrames = 0;
    int64_t fTotalFrames = 0;
    bool fTurboPrev = false;
    uint32_t fLastScsiAct = 0;
    int fScsiBlinkFrames = 0;
    int fPendingAutoSelectTrack = -1;

    // Snapshot mirror for lock-free/minimal-lock UI polling.
    mutable std::mutex fSnapMx;
    AsrSnapshot fSnap;
};

} // namespace ensoniq
} // namespace maquina
