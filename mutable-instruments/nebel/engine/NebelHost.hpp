// NebelHost.hpp - one plugin instance of Maquina Nebel: wraps the vendored
// Clouds Superparasites firmware (Granular, WSOLA Stretch, Parasites Looping
// Delay, Spectral, Oliverb, Resonestor, Kammerl Beat-Repeat, Spectral Clouds)
// at its native 32 kHz rate in 32-frame blocks via BlockStream<32>.
//
// The Superparasites / stmlib headers stay in NebelHost.cpp (compiled via
// plugins/nebel/Engine.cpp + libnebel.a); this header stays clean.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "BlockStream.hpp"
#include "VoiceTypes.hpp"

namespace maquina {

class NebelHost {
public:
    static constexpr double kEngineRate = 32000.0;
    static constexpr int kBlock = 32; // Clouds hardware block size

    NebelHost(const VoiceDef& def, uint32_t seed);
    ~NebelHost();

    NebelHost(const NebelHost&) = delete;
    NebelHost& operator=(const NebelHost&) = delete;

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
    void pitchBend(uint32_t frameOffset, int32_t value);
    void controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value);

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames);
    void process(float* outL, float* outR, uint32_t frames) { process(nullptr, nullptr, outL, outR, frames); }
    void resetTiming();

    // test hooks
    uint64_t underruns() const { return fStream.underruns(); }

    struct Engine;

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
    void runBlock(uint64_t firstFrame, const float* inL, const float* inR, float* outL, float* outR);

    static constexpr int kMaxEvents = 1024;

    const VoiceDef& fDef;
    std::vector<float> fDefaults;
    std::vector<std::atomic<float>> fValues;
    std::atomic<double> fTempo { 120.0 };
    std::unique_ptr<Engine> fEngine;
    BlockStream<kBlock> fStream;

    Event fEvents[kMaxEvents];
    uint32_t fEventHead = 0, fEventCount = 0;

    enum Ix {
        kMode, kQuality,
        kPosition, kSize, kPitch, kDensity, kTexture,
        kDryWet, kStereo, kFeedback, kReverb,
        kFreeze, kReverse, kSync, kInGain, kMidiPitch,
        kNumIx
    };
    int fIx[kNumIx];
};

} // namespace maquina
