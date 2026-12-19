// ArrayEngine.hpp - clean-room stereo granular, delay/beat-slicer, reverb, and
// Plaits-wavetable texture processor inspired by Mutable Instruments Beads.
//
// Fixed 48 kHz internal rate, 24-frame blocks (zero-resampling at 48 kHz via
// BlockStream<24>), zero heap allocations on the audio thread, and zero mutable
// global state so multiple plugin instances run in strict isolation.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

#include "ArrayUnits.hpp"

namespace maquina::array_dsp {

constexpr double kRate = 48000.0;
constexpr int kMaxBlock = 24;
constexpr int kMaxGrains = 30;
constexpr int kBufFrames = 384000; // 8.0 s stereo at 48 kHz (~3.07 MB)

enum Quality : uint8_t {
    kQualityCold = 0,     // 32 kHz 12-bit, 4 s, Clouds digital character
    kQualitySunny = 1,    // 48 kHz 16-bit, 4 s, hi-fi warm tape
    kQualityScorched = 2, // 24 kHz u-law, 8 s, cassette wow/flutter & saturation
    kQualityBright = 3,   // 24 kHz 12-bit, 8 s, crispy lo-fi extended buffer
};

enum SeedMode : uint8_t {
    kSeedLatched = 0, // Continuous grain spawning
    kSeedGated = 1,   // Spawns while MIDI gate is held
    kSeedTrigger = 2, // Spawns grain(s) on MIDI note-on
};

enum SourceMode : uint8_t {
    kSourceAudio = 0,     // External stereo audio input
    kSourceWavetable = 1, // Internal Plaits 8-bank wavetable oscillator
    kSourceBoth = 2,      // External audio + internal wavetable summed
};

struct Params {
    int time = 48;        // 0..127
    int density = 24;     // -64..+63 (0 = center, <0 regular, >0 random)
    int size = 82;        // 0..127 (0..51 reverse, 52..126 forward, 127 = Delay inf)
    int shape = 72;       // 0..127 (Box -> Perc -> Bell -> Reversed)
    int pitch = 0;        // -24..+24 semitones

    int randTime = 0;     // -64..+63 (<0 peaky, >0 uniform)
    int randSize = 0;     // -64..+63
    int randShape = 0;    // -64..+63
    int randPitch = 0;    // -64..+63

    int feedback = 32;    // 0..127
    int dryWet = 64;      // 0..127
    int reverb = 36;      // 0..127

    int quality = kQualitySunny; // 0..3
    bool freeze = false;
    int seedMode = kSeedLatched; // 0..2
    bool sync = false;

    int source = kSourceAudio; // 0..2
    int wtBank = 0;            // 0..7
    int inGainDb = 0;          // -12..+24 dB
    int stereo = 64;           // 0..127
    bool midiPitch = true;

    double tempo = 120.0;      // host BPM
};

class Engine {
public:
    explicit Engine(uint32_t seed = 1u);

    void reset();

    void noteOn(uint8_t note, uint8_t velocity);
    void noteOff(uint8_t note);
    void allNotesOff();
    void setPitchBend(float semitones); // typically -2..+2
    void setModWheel(float amount01);   // 0..1 (adds subtle pitch/time vibrato)

    void processBlock(const Params& p, const float* inL, const float* inR,
                      float* outL, float* outR, int frames);

    // Inspection hooks for tests
    int activeGrains() const;
    bool inDelayMode() const { return fDelayMix > 0.5f; }
    bool isFrozen() const { return fFreezeGain < 0.5f; }

private:
    struct Grain {
        bool active = false;
        double readPos = 0.0;   // position in ring buffer [0, kBufFrames)
        double step = 1.0;      // frames per sample (negative = reverse)
        float phase = 0.0f;     // 0..1 envelope progress
        float phaseInc = 0.0f;  // 1 / durationSamples
        float shape = 0.5f;     // 0..1 envelope shape
        float gainL = 1.0f;
        float gainR = 1.0f;
        uint32_t age = 0;
    };

    // Stereo Dattorro-inspired reverb tank (per-instance, zero globals)
    struct Reverb {
        static constexpr int kBufSize = 16384;
        static constexpr int kBufMask = kBufSize - 1;
        std::vector<float> buf;
        int writeIdx = 0;
        float lp1 = 0.0f, lp2 = 0.0f;
        float hp1 = 0.0f, hp2 = 0.0f;
        float lfoPhase = 0.0f;

        void init();
        void clear();
        void process(float inL, float inR, float amount, float& outL, float& outR);
    };

    // Quality codec & feedback conditioning state
    struct Codec {
        float holdL = 0.0f, holdR = 0.0f;
        float prevL = 0.0f, prevR = 0.0f;
        float ratePhase = 0.0f;
        float lpL = 0.0f, lpR = 0.0f;
        float dcInL = 0.0f, dcOutL = 0.0f;
        float dcInR = 0.0f, dcOutR = 0.0f;
        float fbLpL = 0.0f, fbLpR = 0.0f;
        float wowPhase = 0.0f, flutterPhase = 0.0f;
        float envLevel = 0.0f;

        void clear();
    };

    // Internal Plaits wavetable oscillator (band-limited integrated tables)
    struct WtOsc {
        float phaseL = 0.0f;
        float phaseR = 0.25f;
        float diffPrevL = 0.0f, diffLpL = 0.0f;
        float diffPrevR = 0.0f, diffLpR = 0.0f;
        float env = 0.0f;
        float waveSmooth = 0.0f;
        float freqSmooth = 130.81278f;

        void clear();
        void sample(int bank, float wavePos, float freqHz, float& outL, float& outR);
    };

    // PRNG helpers (per-instance xorshift32)
    uint32_t nextRand();
    float randUniform01();    // [0, 1)
    float randBipolar();      // [-1, 1]
    float attenurandom(int knob); // Beads peaky (<0) / uniform (>0)

    void readRingHermite(double pos, float& outL, float& outR) const;
    static float grainEnvelope(float u, float shape);
    void spawnGrain(const Params& p, float activeBufFrames, float totalPitchSt);

    uint32_t fSeed = 1u;
    uint32_t fRng = 1u;
    uint32_t fGrainAgeCounter = 0;

    std::vector<float> fBufL;
    std::vector<float> fBufR;
    int fWritePos = 0;
    uint32_t fRecordedFrames = 0;

    Grain fGrains[kMaxGrains];
    float fNextGrainSamples = 0.0f;
    float fGrainEnergySmooth = 1.0f;

    // Delay / Beat-Slicer state (SIZE = 127)
    float fDelayMix = 0.0f;
    double fDelayTimeSmooth = 12000.0;
    float fDelayPitchPhase = 0.0f;
    float fDelayEnvPhase = 0.0f;

    // Feedback memory (last processed sample)
    float fFbL = 0.0f, fFbR = 0.0f;

    // Smoothed controls
    float fFreezeGain = 1.0f; // 1 = recording, 0 = frozen
    float fTimeSmooth = 48.0f / 127.0f;
    float fDryWetSmooth = 64.0f / 127.0f;
    float fFeedbackSmooth = 32.0f / 127.0f;
    float fReverbSmooth = 36.0f / 127.0f;
    float fInGainSmooth = 1.0f;
    float fStereoSmooth = 64.0f / 127.0f;
    float fPitchSmooth = 0.0f;

    // MIDI / note state
    bool fNoteGate = false;
    int fMidiNote = 60;      // C4 = 0 st offset
    float fMidiVel = 0.85f;
    float fPitchBendSt = 0.0f;
    float fModWheel = 0.0f;
    bool fPendingTrigger = false;
    int fPendingBurst = 0;

    Codec fCodec;
    WtOsc fWtOsc;
    Reverb fReverb;
};

} // namespace maquina::array_dsp
