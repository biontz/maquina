// CvVoiceEngine.hpp - CV Voice: a monophonic MIDI-to-CV voice. 1 V/oct pitch
// with glide, gate, trigger, velocity and two mod CVs, each sent to a socket of
// the user's choice through the CvBus (Maquina ES Out turns it into audio).
//
// The bus carries one value per block, so gates and triggers are block-quantised
// (128 frames = 2.7 ms at 48 kHz). The engine makes sure nothing gets lost to
// that: a gate is high for at least one block, and a retriggered gate or trigger
// goes low for one block first.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvBus.hpp"
#include "CvEnvelope.hpp"
#include "CvSockets.hpp"
#include "CvWrite.hpp"

#include <cmath>
#include <cstdint>

namespace maquina::cv {

enum class NotePriority : int { Last = 0, Low, High, Count };
enum class GlideMode : int { Off = 0, Always, Legato, Count };
enum class GlideShape : int { Linear = 0, Exponential, Count }; // constant time / RC (303 style)
enum class ModSource : int { ModWheel = 0, Aftertouch, PitchBend, Velocity, Cc, Count };

constexpr int kVoiceMods = 2;
constexpr int kVoiceEnvs = 2;
constexpr int kNoteStack = 16;

struct VoiceSettings {
    int pitchOut = kEsx8CvFirst;  // ESX-8CV 1
    int gateOut = kEs5GateFirst;  // ES-5 Gate 1
    int trigOut = kSocketOff;
    int velOut = kSocketOff;
    int modOut[kVoiceMods] = {kSocketOff, kSocketOff};
    int channel = 0; // 0 = omni, 1..16
    NotePriority priority = NotePriority::Last;
    GlideMode glideMode = GlideMode::Off;
    GlideShape glideShape = GlideShape::Linear;
    float glideMs = 100.f;
    bool retrigger = true;  // a legato note makes a new gate
    int rootNote = 48;      // this note is 0 V (C3)
    int transposeOct = 0;
    int semitone = 0;
    float fineCents = 0.f;
    int bendRange = 2;      // semitones
    MacroRange velRange = MacroRange::Uni5;
    ModSource modSource[kVoiceMods] = {ModSource::ModWheel, ModSource::Aftertouch};
    int modCc[kVoiceMods] = {1, 74};
    MacroRange modRange[kVoiceMods] = {MacroRange::Uni5, MacroRange::Uni5};
    float modSlewMs[kVoiceMods] = {0.f, 0.f};
    float cvGateVolts = 5.f; // level of a gate or trigger sent to a CV socket
    float trigMs = 5.f;
    // Env 1 / Env 2: ADSR on the voice gate, scaled by Range and velocity.
    EnvSettings env[kVoiceEnvs];
    int envOut[kVoiceEnvs] = {kSocketOff, kSocketOff};
    MacroRange envRange[kVoiceEnvs] = {MacroRange::Uni5, MacroRange::Uni5};
    float envVel[kVoiceEnvs] = {0.f, 0.f}; // 0..1: how much velocity scales the envelope
    // Tuning (CvVcoProfiles.hpp, docs/calibration.md): pitch volts = nominal * scale + offset.
    float pitchScale = 1.f;
    float pitchOffsetVolts = 0.f;
};

class CvVoiceEngine {
public:
    VoiceSettings s;

    // Calibration (CvCalibration.hpp) drives the pitch socket and the gate
    // directly while it runs: socket volts, no glide, bend or tuning.
    struct Override {
        bool active = false;
        float volts = 0.f;
        bool gate = false;
    } cal;

    void reset()
    {
        fCount = 0;
        fSustain = false;
        fGapPending = fMinGatePending = false;
        fLastGate = false;
        fTrig.clear();
        fBend = 0.f;
        fChannelAt = 0.f;
        fPolyAt = 0.f;
        fModWheel = 0.f;
        for (float &c : fCc) c = 0.f;
        for (int m = 0; m < kVoiceMods; ++m) fModPrimed[m] = false;
        fCurNote = -1;
        fPitch = fTarget = float(s.rootNote); // 0 V until the first note
        fGliding = false;
        fJumped = true;
        fLastBend = 0.f;
        for (int e = 0; e < kVoiceEnvs; ++e) {
            fEnv[e].reset();
            fEnvVolts[e] = 0.f;
        }
    }

    // One MIDI message (in order of arrival).
    void midi(const uint8_t *d, uint32_t size)
    {
        if (size < 1) return;
        const uint8_t st = d[0] & 0xf0;
        if (st < 0x80 || st > 0xe0) return;
        if (s.channel > 0 && (d[0] & 0x0f) + 1 != s.channel) return;
        const uint8_t a = size > 1 ? d[1] & 0x7f : 0, b = size > 2 ? d[2] & 0x7f : 0;
        switch (st) {
        case 0x90:
            if (b > 0) noteOn(a, b);
            else noteOff(a);
            break;
        case 0x80: noteOff(a); break;
        case 0xa0:
            if (a == fCurNote) fPolyAt = float(b) / 127.f;
            break;
        case 0xb0:
            fCc[a] = float(b) / 127.f;
            if (a == 1) fModWheel = fCc[a];
            else if (a == 64) sustain(b >= 64);
            else if (a == 120 || a == 123) allNotesOff();
            break;
        case 0xd0: fChannelAt = float(a) / 127.f; break;
        case 0xe0: fBend = float((int(b) << 7 | a) - 8192) / 8192.f; break;
        }
    }

    // Once per block: glide, gates, write everything to the bus.
    void process(CvBus &bus, uint32_t frames, double sampleRate)
    {
        // Glide (in semitones), one step per block.
        const bool jumped = fJumped;
        fJumped = false;
        const bool moving = fGliding || fBend != fLastBend;
        fLastBend = fBend;
        if (fGliding) {
            if (s.glideShape == GlideShape::Linear) {
                const float step = fGlideRate * float(frames);
                const float d = fTarget - fPitch;
                if (std::fabs(d) <= step) { fPitch = fTarget; fGliding = false; }
                else fPitch += d > 0.f ? step : -step;
            } else {
                // Time constant: 95 % of the way after the glide time.
                const double tau = std::fmax(1.0, double(s.glideMs) * 0.001 * sampleRate / 3.0);
                fPitch += (fTarget - fPitch) * float(1.0 - std::exp(-double(frames) / tau));
                if (std::fabs(fTarget - fPitch) < 1e-4f) { fPitch = fTarget; fGliding = false; }
            }
        }

        // Gate.
        bool gate;
        if (fGapPending) {
            gate = false;
            fGapPending = false;
        } else {
            gate = fCount > 0 || fMinGatePending;
            fMinGatePending = false;
        }
        if (cal.active) gate = cal.gate;
        const bool rising = gate && !fLastGate;
        fLastGate = gate;
        const bool trig = fTrig.next(frames);

        // Pitch volts. Glide and bend moves ramp across the block (ES Out draws
        // the line); a note jump and a steady pitch step. Ramping only while
        // moving matters: ES Out may run on another host thread and miss the
        // single block a jump is flagged in.
        fPitchVolts = cal.active ? cal.volts : pitchVolts();

        fOut[0].follow(bus, s.pitchOut);
        fOut[1].follow(bus, s.gateOut);
        fOut[2].follow(bus, s.trigOut);
        fOut[3].follow(bus, s.velOut);
        writeVolts(bus, s.pitchOut, fPitchVolts, moving && !jumped && !cal.active, s.cvGateVolts);
        writeGate(bus, s.gateOut, gate, s.cvGateVolts);
        writeGate(bus, s.trigOut, trig, s.cvGateVolts);
        writeVolts(bus, s.velOut, fVelVolts, false, s.cvGateVolts);

        for (int m = 0; m < kVoiceMods; ++m) {
            float lo, hi;
            macroRangeVolts(s.modRange[m], lo, hi);
            const float target = lo + (hi - lo) * modValue(m);
            if (!fModPrimed[m] || s.modSlewMs[m] <= 0.f) {
                fModVolts[m] = target;
                fModPrimed[m] = true;
            } else {
                const double tau = double(s.modSlewMs[m]) * 0.001 * sampleRate;
                fModVolts[m] += (target - fModVolts[m]) * float(1.0 - std::exp(-double(frames) / tau));
            }
            fOut[4 + m].follow(bus, s.modOut[m]);
            writeVolts(bus, s.modOut[m], fModVolts[m], true, s.cvGateVolts);
        }
        for (int e = 0; e < kVoiceEnvs; ++e) {
            const float level = fEnv[e].process(s.env[e], gate, rising, frames, sampleRate);
            const float vel = s.envVel[e] < 0.f ? 0.f : s.envVel[e] > 1.f ? 1.f : s.envVel[e];
            float lo, hi;
            macroRangeVolts(s.envRange[e], lo, hi);
            fEnvVolts[e] = lo + (hi - lo) * level * (1.f - vel + vel * fVelocity);
            fOut[4 + kVoiceMods + e].follow(bus, s.envOut[e]);
            writeVolts(bus, s.envOut[e], fEnvVolts[e], true, s.cvGateVolts);
        }
        bus.heartbeat();
    }

    // Readouts.
    float envVolts(int e) const { return fEnvVolts[e]; }
    // Semitones from Root Note (glide, transpose, fine, bend), before tuning.
    float nominalSemis() const
    {
        return fPitch - float(s.rootNote) + float(s.transposeOct * 12 + s.semitone) + s.fineCents * 0.01f
            + fBend * float(s.bendRange);
    }
    float pitchVolts() const { return nominalSemis() / 12.f * s.pitchScale + s.pitchOffsetVolts; }
    float lastPitchVolts() const { return fPitchVolts; }
    bool gate() const { return fLastGate; }
    int currentNote() const { return fCurNote; }
    float velocityVolts() const { return fVelVolts; }
    float modVolts(int m) const { return fModVolts[m]; }

private:
    struct Held {
        uint8_t note;
        bool released; // let go while the sustain pedal is down
    };

    void noteOn(uint8_t note, uint8_t vel)
    {
        const bool wasHeld = fCount > 0;
        remove(note);
        if (fCount == kNoteStack) remove(fStack[0].note); // drop the oldest
        fStack[fCount++] = {note, false};
        const int cur = chooseNote();
        if (cur != note) return; // a lower/higher priority note is playing: nothing changes

        float lo, hi;
        macroRangeVolts(s.velRange, lo, hi);
        fVelVolts = lo + (hi - lo) * float(vel) / 127.f;
        fVelocity = float(vel) / 127.f;
        fPolyAt = 0.f;
        setNote(note, wasHeld);
        // A new gate unless it is a legato note with Retrigger off. If the gate is
        // still high (other note, or the last one's minimum gate), go low first.
        if (!wasHeld || s.retrigger) {
            if (fLastGate) fGapPending = true;
            fMinGatePending = true;
        }
        fTrig.trigger(uint32_t(double(s.trigMs) * 0.001 * fSampleRateHint));
    }

    void noteOff(uint8_t note)
    {
        int i = find(note);
        if (i < 0) return;
        if (fSustain) {
            fStack[i].released = true;
            return;
        }
        remove(note);
        if (fCount > 0) {
            const int cur = chooseNote();
            if (cur != fCurNote) setNote(uint8_t(cur), true); // back to a held note, no new gate
        }
    }

    void sustain(bool on)
    {
        fSustain = on;
        if (on) return;
        for (int i = fCount - 1; i >= 0; --i)
            if (fStack[i].released) remove(fStack[i].note);
        if (fCount > 0) {
            const int cur = chooseNote();
            if (cur != fCurNote) setNote(uint8_t(cur), true);
        }
    }

    void allNotesOff()
    {
        fCount = 0;
        fSustain = false;
    }

    void setNote(uint8_t note, bool legato)
    {
        const bool glide = fCurNote >= 0 && s.glideMs > 0.f
            && (s.glideMode == GlideMode::Always || (s.glideMode == GlideMode::Legato && legato));
        fCurNote = note;
        fTarget = float(note);
        if (glide) {
            fGliding = true;
            // Linear: the whole glide takes the glide time, whatever the interval.
            fGlideRate = std::fabs(fTarget - fPitch) / std::fmax(1.f, s.glideMs * 0.001f * float(fSampleRateHint));
        } else {
            fPitch = fTarget;
            fGliding = false;
            fJumped = true;
        }
    }

    int chooseNote() const
    {
        if (fCount == 0) return -1;
        int best = fStack[fCount - 1].note;
        if (s.priority == NotePriority::Low)
            for (int i = 0; i < fCount; ++i) best = fStack[i].note < best ? fStack[i].note : best;
        else if (s.priority == NotePriority::High)
            for (int i = 0; i < fCount; ++i) best = fStack[i].note > best ? fStack[i].note : best;
        return best;
    }

    int find(uint8_t note) const
    {
        for (int i = 0; i < fCount; ++i)
            if (fStack[i].note == note) return i;
        return -1;
    }

    void remove(uint8_t note)
    {
        const int i = find(note);
        if (i < 0) return;
        for (int j = i; j + 1 < fCount; ++j) fStack[j] = fStack[j + 1];
        --fCount;
    }

    float modValue(int m) const
    {
        switch (s.modSource[m]) {
        case ModSource::ModWheel: return fModWheel;
        case ModSource::Aftertouch: return fChannelAt > fPolyAt ? fChannelAt : fPolyAt;
        case ModSource::PitchBend: return 0.5f + 0.5f * fBend;
        case ModSource::Velocity: return fVelocity;
        case ModSource::Cc: return s.modCc[m] >= 0 && s.modCc[m] < 128 ? fCc[s.modCc[m]] : 0.f;
        default: return 0.f;
        }
    }

public:
    // Sample rate for glide times set from MIDI (noteOn runs before process()).
    void setSampleRate(double sr) { fSampleRateHint = sr > 0.0 ? sr : 48000.0; }

private:
    Held fStack[kNoteStack] = {};
    int fCount = 0;
    bool fSustain = false;

    int fCurNote = -1;
    float fPitch = 0.f, fTarget = 0.f, fGlideRate = 0.f;
    bool fGliding = false, fJumped = true;
    double fSampleRateHint = 48000.0;

    bool fGapPending = false, fMinGatePending = false, fLastGate = false;
    BlockPulse fTrig;

    float fBend = 0.f, fLastBend = 0.f, fChannelAt = 0.f, fPolyAt = 0.f, fModWheel = 0.f, fVelocity = 0.f;
    float fCc[128] = {};
    float fVelVolts = 0.f, fPitchVolts = 0.f;
    float fModVolts[kVoiceMods] = {};
    bool fModPrimed[kVoiceMods] = {};
    OutputSocket fOut[4 + kVoiceMods + kVoiceEnvs];
    CvEnvelope fEnv[kVoiceEnvs];
    float fEnvVolts[kVoiceEnvs] = {};
};

} // namespace maquina::cv
