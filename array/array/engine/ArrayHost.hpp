// ArrayHost.hpp - one plugin instance of Maquina Array: wraps ArrayEngine at
// its fixed 48 kHz internal rate in 24-frame blocks via BlockStream<24>
// (zero-resampling pass-through at 48 kHz / Machinista, resampled cleanly at
// 44.1 / 96 kHz).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "ArrayEngine.hpp"
#include "BlockStream.hpp"
#include "VoiceTypes.hpp"

namespace maquina {

class ArrayHost {
public:
    static constexpr double kEngineRate = array_dsp::kRate;
    static constexpr int kBlock = array_dsp::kMaxBlock;

    ArrayHost(const VoiceDef& def, uint32_t seed);
    ~ArrayHost();

    ArrayHost(const ArrayHost&) = delete;
    ArrayHost& operator=(const ArrayHost&) = delete;

    const VoiceDef& def() const { return fDef; }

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

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames);
    void process(float* outL, float* outR, uint32_t frames) { process(nullptr, nullptr, outL, outR, frames); }
    void resetTiming();

    // test hooks
    uint64_t underruns() const { return fStream.underruns(); }
    array_dsp::Params engineParams() const;
    int activeGrains() const;
    bool inDelayMode() const;
    bool isFrozen() const;

private:
    enum class EventKind : uint8_t { NoteOn, NoteOff, Bend, Cc };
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
    std::unique_ptr<array_dsp::Engine> fEngine;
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

    enum Ix {
        kTime, kDensity, kSize, kShape, kPitch,
        kRandTime, kRandSize, kRandShape, kRandPitch,
        kFeedback, kDryWet, kReverb,
        kQuality, kFreeze, kSeedMode, kSync,
        kSource, kWtBank, kInGain, kStereo, kMidiPitch,
        kNumIx
    };
    int fIx[kNumIx];
};

} // namespace maquina
