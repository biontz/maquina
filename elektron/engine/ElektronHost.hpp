// ElektronHost.hpp - Shared Maquina DPF host wrapping gearmulator-md-mm's mdLib
// for both single-engine/FX plugins and All-in-One multi-track Maquina Drum & Mono.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "ElektronMachines.hpp"
#include "VoiceTypes.hpp"

namespace md {
class Device;
}
namespace synthLib {
class Plugin;
}

namespace maquina {

// fwPar encoding shared between ElektronHost and tools/gen_params.py
// Single-track / global params: upper byte == 0 (localPar 0..255).
// Multi-track per-track params: ((track + 1) << 8) | localPar (track 0..15).
namespace elektron_par {
constexpr uint16_t kModel       = 0;
constexpr uint16_t kVoicing     = 1;   // MM: 0=Mono/Multi, 1=Poly-6
constexpr uint16_t kKeyTrack    = 2;   // MD single synths: 0=Off, 1=On
constexpr uint16_t kTrackLevel  = 3;   // Multi-track: track output level 0..127
constexpr uint16_t kTrackMute   = 4;   // Multi-track: track mute 0/1
constexpr uint16_t kTrackOutBus = 5;   // Multi-track: MD 0..6 (AB,A..F) / MM 0..2 (AB,CD,EF)
constexpr uint16_t kTrackInBus  = 6;   // Multi-track MM: 0..3 (None,AB,CD,EF)

constexpr uint16_t kSynthBase   = 10;  // 10..17 = P1..P8
constexpr uint16_t kMdFxBase    = 20;  // 20..27 = AM_D, AM_R, EQ_F, EQ_G, FLT_B, FLT_W, FLT_Q, SRR
constexpr uint16_t kMdRtgBase   = 30;  // 30..37 = DIST, VOL, PAN, DEL, REV, LFOS, LFOD, LFOM
constexpr uint16_t kMdLfoDest   = 38;  // SysEx 0x62 param 1 (dest param)
constexpr uint16_t kMdLfoWave1  = 39;  // SysEx 0x62 param 2
constexpr uint16_t kMdLfoWave2  = 40;  // SysEx 0x62 param 3
constexpr uint16_t kMdLfoMode   = 41;  // SysEx 0x62 param 4

constexpr uint16_t kMdDelayBase = 50;  // 50..57 = SysEx 0x5D 0..7
constexpr uint16_t kMdRevBase   = 60;  // 60..67 = SysEx 0x5E 0..7
constexpr uint16_t kMdMeqBase   = 70;  // 70..77 = SysEx 0x5F 0..7
constexpr uint16_t kMdDynBase   = 80;  // 80..87 = SysEx 0x60 0..7

constexpr uint16_t kMmAmpBase   = 100; // 100..107 = CC 56..63
constexpr uint16_t kMmFltBase   = 110; // 110..117 = CC 72..79
constexpr uint16_t kMmFxBase    = 120; // 120..127 = CC 80..87
constexpr uint16_t kMmLfo1Base  = 130; // 130..137 = CC 88..95
constexpr uint16_t kMmLfo2Base  = 140; // 140..147 = CC 104..111
constexpr uint16_t kMmLfo3Base  = 150; // 150..157 = CC 112..119

inline constexpr uint16_t encodeTrack(int track, uint16_t local)
{
    return uint16_t(((track + 1) << 8) | (local & 0xFF));
}
inline constexpr int trackOf(uint16_t fwPar)
{
    return int(fwPar >> 8) - 1; // -1 for global/single-track, 0..15 for multi-track
}
inline constexpr uint16_t localOf(uint16_t fwPar)
{
    return uint16_t(fwPar & 0xFF);
}
} // namespace elektron_par

class ElektronHost {
public:
    enum class Status : uint8_t {
        Booting = 0,
        Ready,
        NoRom,
        Error
    };

    ElektronHost(const VoiceDef& def, uint32_t seed);
    ~ElektronHost();

    ElektronHost(const ElektronHost&) = delete;
    ElektronHost& operator=(const ElektronHost&) = delete;

    const VoiceDef& def() const { return fDef; }
    elektron::PluginKind kind() const { return fKind; }
    bool isMono() const { return !elektron::isDrumKind(fKind); }
    bool isFx() const { return elektron::isFxKind(fKind); }
    bool isMultiTrack() const { return elektron::isMultiTrackKind(fKind); }
    int numTracks() const { return elektron::numTracksForKind(fKind); }

    Status status() const { return fStatus.load(std::memory_order_acquire); }
    bool isReady() const { return status() == Status::Ready; }
    bool isSleeping() const { return fSleeping.load(std::memory_order_acquire); }
    void waitUntilReady(); // blocks until boot thread finishes (for CLI tests)

    void setSampleRate(double hostRate);
    uint32_t latencyFrames() const { return 64; }

    void setParam(uint32_t index, float value);
    float getParam(uint32_t index) const;
    float defaultParam(uint32_t index) const;
    void resetToDefaults();

    void setNoteFollowsPitch(bool on);
    bool noteFollowsPitch() const;
    void setTempo(double bpm);
    void setTransport(bool, double, double, double) {}

    void noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity, uint8_t channel = 0);
    void noteOff(uint32_t frameOffset, uint8_t note, uint8_t channel = 0);
    void pitchBend(uint32_t frameOffset, int32_t value, uint8_t channel = 0);
    void controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value, uint8_t channel = 0);

    void processMulti(const float* inL, const float* inR, float* const* outs, uint32_t numOut, uint32_t frames);
    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames);
    void process(float* outL, float* outR, uint32_t frames) { process(nullptr, nullptr, outL, outR, frames); }
    void resetTiming();

    // Test hooks
    uint64_t underruns() const;

private:
    struct MachineRuntime {
        std::unique_ptr<md::Device> dev;
        std::unique_ptr<synthLib::Plugin> plugin;
        int initialModel = -1;
        bool initialPoly = false;
        std::array<int, 16> initialTrackModels {};
        std::vector<int> initialApplied;
    };

    enum class MidiKind : uint8_t { NoteOn, NoteOff, Bend, Cc };
    struct QueuedMidi {
        uint32_t offset;
        MidiKind kind;
        uint8_t channel;
        uint8_t a, b;
        int32_t bend;
    };

    void ensureBootStarted();
    void bootWorker();
    void adoptReadyMachine();
    void sendSysex(const std::vector<uint8_t>& bytes);
    void sendShort(uint8_t status, uint8_t d1, uint8_t d2, uint32_t offset = 0);
    void applyModelAndVoicing(int modelIdx, bool poly);
    void applySingleParam(uint16_t fwPar, uint8_t val);
    void applySingleParamTo(synthLib::Plugin& plugin, uint16_t fwPar, uint8_t val, bool poly) const;
    void applyTrackRoutingTo(synthLib::Plugin& plugin, int track, uint8_t outBus, uint8_t inBus) const;
    void applyAllParams();
    void applyTrackParams(int track);
    void applyTempoIfChanged();
    void triggerFxGateOpen();
    void triggerFxGateOpenTo(synthLib::Plugin& plugin) const;
    bool hasPendingParamChanges() const;
    int paramIndexForFwPar(uint16_t fwPar) const;
    uint8_t currentValU8(uint32_t index) const;
    uint8_t trackValU8(int track, uint16_t localPar, uint8_t fallback = 0) const;

    static constexpr uint32_t kMaxBlock = 256;
    static constexpr uint32_t kMidiQueueCap = 512;

    const VoiceDef& fDef;
    elektron::PluginKind fKind;
    std::vector<float> fDefaults;
    std::vector<std::atomic<float>> fValues;
    std::vector<int> fApplied; // audio-thread shadow of last applied integer values

    std::atomic<double> fHostRate { 48000.0 };
    double fConfiguredRate = 0.0;
    std::atomic<double> fTempo { 120.0 };
    double fAppliedTempo = 0.0;

    std::atomic<Status> fStatus { Status::Booting };
    std::atomic<bool> fBootStarted { false };
    std::atomic<bool> fCancelBoot { false };
    std::thread fBootThread;

    // Published once from bootWorker() to audio thread via atomic handoff
    std::unique_ptr<MachineRuntime> fPendingMachine;
    std::atomic<bool> fMachinePublished { false };
    std::unique_ptr<MachineRuntime> fRuntime; // owned strictly by audio thread once adopted

    // Audio-thread state for model/voicing switch settling
    int fAppliedModel = -1;
    bool fAppliedPoly = false;
    std::array<int, 16> fAppliedTrackModel {};
    uint32_t fTrackFlushMask = 0;
    uint32_t fPostSwitchSettleFrames = 0;
    bool fNeedsFullParamFlush = false;
    bool fFxGateNeedsRetrig = false;

    // Smart Auto-Sleep (zero-CPU silence bypass) & hot-path dirty tracking
    std::atomic<bool> fSleeping { false };
    std::atomic<bool> fParamsDirty { true };
    uint32_t fSilentFrames = 0;
    uint32_t fMidiOutDrainTick = 0;
    int fActiveNotes = 0;

    // Fixed RT-safe MIDI event queue (populated during run() before process())
    QueuedMidi fMidiQueue[kMidiQueueCap];
    uint32_t fMidiCount = 0;

    // Audio scratch buffers for chunked mdLib processing
    std::array<float, kMaxBlock> fInL {}, fInR {};
    std::array<std::array<float, kMaxBlock>, 6> fOut {};
};

} // namespace maquina
