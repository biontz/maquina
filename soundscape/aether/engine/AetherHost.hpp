// AetherHost.hpp - one plugin instance of Maquina Aether or Maquina Aether FX:
// wraps AetherEngine at its fixed 48 kHz internal rate in 32-frame blocks via
// BlockStream<32> (zero-resampling pass-through at 48 kHz / Machinista, resampled
// transparently at 44.1 / 96 kHz).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "AetherEngine.hpp"
#include "BlockStream.hpp"
#include "VoiceTypes.hpp"

namespace maquina {

class AetherHost {
public:
    static constexpr double kEngineRate = aether::kRate;
    static constexpr int kBlock = aether::kMaxBlock;

    AetherHost(const VoiceDef& def, uint32_t seed);
    ~AetherHost();

    AetherHost(const AetherHost&) = delete;
    AetherHost& operator=(const AetherHost&) = delete;

    const VoiceDef& def() const { return fDef; }
    bool isFx() const { return fDef.voice == kAetherFxVoice; }

    void setSampleRate(double hostRate);
    uint32_t latencyFrames() const { return fStream.latency(); }

    void setParam(uint32_t index, float value);
    float getParam(uint32_t index) const;
    float defaultParam(uint32_t index) const;
    void resetToDefaults();

    void setNoteFollowsPitch(bool) {}
    bool noteFollowsPitch() const { return false; }
    void setTempo(double bpm);
    void setTransport(bool, double, double, double) {}

    void noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity);
    void noteOff(uint32_t frameOffset, uint8_t note);
    void pitchBend(uint32_t frameOffset, int32_t value); // -8192..8191: +-2 semitones
    void controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value);
    void aftertouch(uint32_t frameOffset, uint8_t pressure);

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames);
    void process(float* outL, float* outR, uint32_t frames) { process(nullptr, nullptr, outL, outR, frames); }
    void resetTiming();

    // test hooks
    uint64_t underruns() const { return fStream.underruns(); }
    aether::Params engineParams() const;

private:
    enum class EventKind : uint8_t { NoteOn, NoteOff, Bend, Cc, Aftertouch };
    struct Event {
        double frame;
        EventKind kind;
        uint8_t a, b;
        int32_t value;
    };

    int paramInt(int index) const;
    void pushEvent(const Event& e);
    void applyEvent(const Event& e);
    void updateMonoNote();
    void runBlock(uint64_t firstFrame, const float* inL, const float* inR, float* outL, float* outR);

    static constexpr int kMaxEvents = 1024;

    const VoiceDef& fDef;
    std::vector<float> fDefaults;
    std::vector<std::atomic<float>> fValues;
    std::atomic<double> fTempo { 120.0 };
    std::unique_ptr<aether::Engine> fEngine;
    BlockStream<kBlock> fStream;

    Event fEvents[kMaxEvents];
    uint32_t fEventHead = 0, fEventCount = 0;

    // Mono last-note-priority stack + sustain
    uint8_t fHeld[128] = {};
    uint8_t fSustained[128] = {};
    uint8_t fStack[128] = {};
    uint8_t fVel[128] = {};
    int fStackSize = 0;
    bool fSustainPedal = false;
    uint8_t fLastNote = 48;
    float fLastVel = 1.f;

    // Parameter indices (findSymbol; -1 if absent on Synth or FX)
    enum Ix {
        kAlgorithm, kBasis, kOctave, kTuneFine, kKeyTrack, kMorph, kWarp, kSpan, kScan, kFuse,
        kMode, kLevel, kAttack, kRelease, kGlide, kVelocity,
        kFxMode, kProcMode, kInGain, kInputMode, kSoftClip,
        kField, kTime, kForm, kCell, kSeed, kFeed, kMix, kSync,
        kShimmerOn, kShimmerMix, kShimmerPitch, kShimmerDecay, kShimmerTone,
        kModNorm, kLfoRate, kLfoWave, kLfoDepth, kEnvDepth, kAtDepth, kEnvSens,
        kModMorph, kModBasis, kModField, kModTime, kModForm, kModCell, kModFeed,
        kRngMode, kRngRate, kRngChaos, kRngSlew,
        kSlothSpeed, kSlothBal,
        kWogMode, kWogRate, kWogEgo, kWogLag,
        kM1Src, kM1Dst, kM1Amt, kM1Off,
        kM2Src, kM2Dst, kM2Amt, kM2Off,
        kM3Src, kM3Dst, kM3Amt, kM3Off,
        kM4Src, kM4Dst, kM4Amt, kM4Off,
        kLfoOn, kRngOn, kSlothOn, kWogOn,
        kNumIx
    };
    int fIx[kNumIx];
};

} // namespace maquina
