// AetherEngine.hpp - unified stereo soundscape/texture synthesizer and spatial FX
// engine for Maquina Aether & Maquina Aether FX.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

#include "AetherFilter.hpp"
#include "AetherGenerator.hpp"
#include "AetherMod.hpp"
#include "AetherProcessor.hpp"
#include "AetherShimmer.hpp"
#include "AetherUnits.hpp"

namespace maquina::aether {

struct Params {
    // Operating mode
    bool isFx = false;

    // Synth Generator
    int algorithm = 0;         // 0..kNumAlgos-1
    float basisSemi = 0.f;     // -36..+36 semitones around C3 (48) / played note
    float octave = 0.f;        // -2..+2 octaves
    float tuneFineCt = 0.f;    // -100..+100 cents
    bool keyTrack = true;      // MIDI notes transpose BASIS
    float morph = 0.35f;       // 0..1
    float warp = 0.f;          // -1..+1
    float span = 0.25f;        // -1..+1
    float scan = 0.30f;        // 0..1
    float fuse = 0.f;          // -1..+1

    // Synth VCA / Play
    bool drone = false;        // MODE: GATE (false) / DRONE (true)
    float level = 0.80f;       // 0..1 pre-FX stereo VCA level
    float attackSec = 0.18f;
    float releaseSec = 0.85f;
    float glideSec = 0.04f;
    float velocityAmt = 0.50f; // 0..1

    // FX Input Conditioning & Processor Override
    int procMode = 0;          // Synth: 0 Auto, 1 Chamber, 2 Diffuse, 3 BBD Taps
    ProcMode fxProcMode = ProcMode::Diffuse;
    float inGainLin = 1.f;     // -18..+18 dB linear
    bool monoIn = false;       // INPUT: STEREO (false) / MONO (true)
    bool softClipIn = false;   // Soft Clip toggle

    // Filter & Processor (shared)
    float field = 0.f;         // -1..+1 DJ LP/HP filter
    float timeSec = 0.085f;    // root delay scaling (already sync-resolved)
    float form = 0.55f;        // 0..1 diffusion/density
    float cell = 0.f;          // -1..+1 frequency shifter
    int seed = 17;             // 0..127 tap/notch spread seed
    float feed = 0.38f;        // -1..+1 feedback + shifter/comb routing
    float mix = 0.45f;         // 0..1 dry/wet processor mix

    // Optional Toggleable Shimmer Stage (0% CPU when shimmerOn == false)
    bool shimmerOn = false;
    float shimmerMix = 0.35f;      // 0..1
    float shimmerPitchSemi = 12.f; // -12..+12 st
    float shimmerDecay = 0.65f;    // 0..1
    float shimmerToneHz = 3600.f;  // 900..8000 Hz

    // Cascading Modulation
    bool lfoOn = true;
    ModNorm modNorm = ModNorm::Cascade;
    LfoWave lfoWave = LfoWave::Sine;
    float lfoRateHz = 0.35f;
    float lfoDepth = 0.30f;    // 0..1
    float envDepth = 0.35f;    // 0..1 (Synth: env depth, FX: env follower sensitivity)
    float atDepth = 0.25f;     // 0..1 aftertouch + mod wheel depth
    float atten[5] = {};       // 5 bipolar attenuverters (-1..+1)

    // Chaos Modulators (Synth: Shift Register, Strange Attractor, Wander)
    bool rngOn = true;
    bool rngClocked = false;
    float rngRateHz = 2.0f;    // already clock-resolved
    float rngChaos = 0.45f;    // 0..1
    float rngSlew = 0.15f;     // 0..1
    bool attrOn = true;
    AttrSpeed attrSpeed = AttrSpeed::Slow;
    float attrBal = 0.f;       // -1..+1
    bool wndOn = true;
    bool wndClocked = false;
    float wndRateHz = 1.5f;    // already clock-resolved
    float wndCluster = 0.55f;  // 0..1 (step clustering -> full scatter)
    float wndLag = 0.45f;      // 0..1 (chasing jitter lag)
    float tempoBpm = 120.f;    // host BPM for clocked Shift-Reg / Dual Drone

    // 4-Slot Flexible Modulation Routing Matrix (Source / Destination / Amount / Offset)
    ModSlot matrix[4] = {};
};

class Engine {
public:
    explicit Engine(uint32_t seed = 1, bool isFx = false);

    void reset();
    void setParams(const Params& p) { fParams = p; }
    const Params& params() const { return fParams; }

    // Synth performance controls
    void setNote(float midiNote, float velocity, bool gate);
    void setPitchBend(float semitones) { fBendSemi = semitones; }
    void setModWheel(float val) { fModWheel = val; }
    void setAftertouch(float val) { fAftertouch = val; }

    // Render n <= kMaxBlock frames at 48 kHz. inL/inR may be null for Synth mode.
    void render(const float* inL, const float* inR, float* outL, float* outR, int n);

    // Test & telemetry accessors
    float currentVca() const { return fMod.currentEnv(); }
    void tapLevels(float out[4]) const { fProcessor.tapLevels(out); }
    const AetherMod& mod() const { return fMod; }

private:
    uint32_t fSeed = 1;
    bool fIsFx = false;
    Params fParams;

    AetherGenerator fGen;
    AetherFilter fFilter;
    AetherProcessor fProcessor;
    AetherShimmer fShimmer;
    AetherMod fMod;

    // Performance state
    float fTargetNote = 48.f; // C3 default drone pitch
    float fGlideNote = 48.f;
    float fVelGain = 1.f;
    bool fGate = false;
    float fBendSemi = 0.f;
    float fModWheel = 0.f;
    float fAftertouch = 0.f;
    float fLfoRateFb = 0.f;

    // Smoothed parameters
    bool fSmInit = false;
    float fSmMorph = 0.35f, fSmWarp = 0.f, fSmSpan = 0.25f, fSmScan = 0.30f, fSmFuse = 0.f;
    float fSmField = 0.f, fSmForm = 0.55f, fSmCell = 0.f, fSmFeed = 0.38f, fSmMix = 0.45f;
    float fSmLevel = 0.80f, fSmTime = 0.085f, fSmInGain = 1.f;
    float fSmBasis = 0.f;
};

} // namespace maquina::aether
