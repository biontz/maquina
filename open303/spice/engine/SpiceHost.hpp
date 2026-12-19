// SpiceHost.hpp - one plugin instance of Maquina Spice around Robin Schmidt's
// Open303 diode-ladder TB-303 engine (libspice.a).
//
// Runs natively at the host sample rate (zero resampling latency), with
// sample-accurate MIDI note-on/off, velocity-threshold accent, legato slide,
// pitch bend (+-2 semitones), sustain pedal, and All Notes Off.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include "VoiceTypes.hpp"

namespace maquina {

class SpiceHost {
public:
    SpiceHost(const VoiceDef& def, uint32_t seed);
    ~SpiceHost();

    SpiceHost(const SpiceHost&) = delete;
    SpiceHost& operator=(const SpiceHost&) = delete;

    const VoiceDef& def() const { return fDef; }

    void setSampleRate(double hostRate);
    uint32_t latencyFrames() const { return 0; }

    void setParam(uint32_t index, float value);
    float getParam(uint32_t index) const;
    float defaultParam(uint32_t index) const;
    void resetToDefaults();

    void setNoteFollowsPitch(bool) {}
    bool noteFollowsPitch() const { return false; }
    void setTempo(double) {}
    void setTransport(bool, double, double, double) {}

    void noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity);
    void noteOff(uint32_t frameOffset, uint8_t note);
    void pitchBend(uint32_t frameOffset, int32_t value); // -8192..8191: +-2 semitones
    void controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value);

    void process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames);
    void process(float* outL, float* outR, uint32_t frames) { process(nullptr, nullptr, outL, outR, frames); }
    void resetTiming();

    struct Engine;

private:
    enum class EventKind : uint8_t { NoteOn, NoteOff, Bend, Cc };
    struct Event {
        uint32_t frame;
        EventKind kind;
        uint8_t a, b;
        int32_t value;
    };

    int paramInt(int index) const;
    void pushEvent(const Event& e);
    void applyParams();
    void applyEvent(const Event& e);

    static constexpr int kMaxEvents = 1024;

    const VoiceDef& fDef;
    std::vector<float> fDefaults;
    std::vector<std::atomic<float>> fValues;
    std::unique_ptr<Engine> fEngine;
    double fSampleRate = 48000.0;

    Event fEvents[kMaxEvents];
    uint32_t fEventHead = 0, fEventCount = 0;

    bool fSustainPedal = false;
    bool fSustained[128] = {};
    bool fHeld[128] = {};

    int fIx[20];
};

} // namespace maquina
