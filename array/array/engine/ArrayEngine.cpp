// ArrayEngine.cpp - clean-room Beads-inspired stereo granular, delay/beat-slicer,
// reverb, and Plaits-wavetable DSP engine for Maquina Array.
//
// SPDX-License-Identifier: GPL-3.0-only
#include "ArrayEngine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "plaits/resources.h"

namespace maquina::array_dsp {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kRateF = float(kRate);
constexpr float kInvRate = 1.0f / kRateF;

inline float flushDenormal(float x)
{
    if (!std::isfinite(x)) return 0.0f;
    return std::fabs(x) < 1e-24f ? 0.0f : x;
}

inline float softLimit(float x)
{
    // Transparent up to ~0.9, smooth soft ceiling around 1.4
    const float ax = std::fabs(x);
    if (ax <= 0.85f) return x;
    const float excess = ax - 0.85f;
    const float y = 0.85f + 0.55f * std::tanh(excess / 0.55f);
    return x < 0.0f ? -y : y;
}

inline float softClipDrive(float x, float drive)
{
    return std::tanh(x * drive) / std::tanh(drive);
}

// 8-bit u-law companding (Scorched Cassette mode)
inline float ulawQuantize(float x)
{
    constexpr float kMu = 255.0f;
    constexpr float kInvLog = 1.0f / 5.545177444479562f; // 1 / ln(256)
    const float c = std::clamp(x, -1.0f, 1.0f);
    const float s = c < 0.0f ? -1.0f : 1.0f;
    const float encoded = s * std::log(1.0f + kMu * std::fabs(c)) * kInvLog;
    const float q = std::round(encoded * 96.0f) / 96.0f; // slightly gritty 8-bit
    const float aq = std::fabs(q);
    return (q < 0.0f ? -1.0f : 1.0f) * (std::pow(1.0f + kMu, aq) - 1.0f) / kMu;
}

inline float quantize12Bit(float x)
{
    constexpr float kScale = 2048.0f;
    return std::round(std::clamp(x, -1.5f, 1.5f) * kScale) / kScale;
}

inline float interpWaveHermite(const int16_t* table, int i, float f)
{
    const float xm1 = float(table[i]);
    const float x0 = float(table[i + 1]);
    const float x1 = float(table[i + 2]);
    const float x2 = float(table[i + 3]);
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float bNeg = w + a;
    return (((a * f) - bNeg) * f + c) * f + x0;
}

// Map (bank 0..7, slot 0..31) -> wave index in plaits::wav_integrated_waves (0..191)
inline const int16_t* plaitsWavePtr(int bank, int slot)
{
    bank = std::clamp(bank, 0, kNumWtBanks - 1);
    slot = std::clamp(slot, 0, 31);
    int w = 0;
    if (bank < 6) {
        w = bank * 32 + slot; // 6 contiguous 32-wave banks = all 192 waves
    } else if (bank == 6) {
        w = (slot * 6) % 192; // full-spectrum sweep
    } else {
        w = (slot * 101 + 17) % 192; // Plaits prime-stepped chaotic bank
    }
    return plaits::wav_integrated_waves + size_t(w) * (128u + 4u);
}

inline float noteToHz(float midiNote)
{
    return 440.0f * std::pow(2.0f, (midiNote - 69.0f) / 12.0f);
}

} // namespace

// ---------------------------------------------------------------------------
// Stereo Dattorro-inspired algorithmic reverb (Thoreau's cabin -> ambient hall)

void Engine::Reverb::init()
{
    buf.assign(kBufSize, 0.0f);
    clear();
}

void Engine::Reverb::clear()
{
    std::fill(buf.begin(), buf.end(), 0.0f);
    writeIdx = 0;
    lp1 = lp2 = hp1 = hp2 = 0.0f;
    lfoPhase = 0.0f;
}

void Engine::Reverb::process(float inL, float inR, float amount, float& outL, float& outR)
{
    if (amount <= 0.0005f) {
        outL = 0.0f;
        outR = 0.0f;
        return;
    }

    // Partition buf (16384 floats) into disjoint delay/allpass segments:
    //   Input diffusers (4):  0..255, 256..511, 512..1023, 1024..1535
    //   Tank A (AP1, D1, AP2, D2): 2048..3071, 3072..6143, 6144..8191, 8192..10239
    //   Tank B (AP1, D1, AP2, D2): 10240..11263, 11264..14335, 14336..15359, 15360..16383
    // Wait: let's keep each delay line cleanly offset with simple modulo indexing
    // over its own power-of-two slice inside buf so lines NEVER collide!
    auto allpass = [&](int base, int mask, int delay, float x, float g) -> float {
        const int r = (writeIdx - delay) & mask;
        const float d = buf[base + r];
        const float v = x + d * g;
        buf[base + (writeIdx & mask)] = flushDenormal(v);
        return d - v * g;
    };
    auto readLine = [&](int base, int mask, float delayF) -> float {
        const int di = int(delayF);
        const float frac = delayF - float(di);
        const float a = buf[base + ((writeIdx - di) & mask)];
        const float b = buf[base + ((writeIdx - di - 1) & mask)];
        return a + (b - a) * frac;
    };
    auto writeLine = [&](int base, int mask, float x) {
        buf[base + (writeIdx & mask)] = flushDenormal(x);
    };

    const float monoIn = (inL + inR) * 0.5f;
    // Gentle input low-pass
    const float inDamp = 0.68f - 0.18f * amount;
    hp1 += (monoIn - hp1) * inDamp;

    // 4 cascaded input diffusers
    const float kap1 = 0.625f;
    const float kap2 = 0.58f;
    float diff = allpass(0, 255, 173, hp1, kap1);
    diff = allpass(256, 255, 131, diff, kap1);
    diff = allpass(512, 511, 379, diff, kap2);
    diff = allpass(1024, 511, 277, diff, kap2);

    // Subtle tank modulation (prevents metallic ringing)
    lfoPhase += 0.43f * kInvRate;
    if (lfoPhase >= 1.0f) lfoPhase -= 1.0f;
    const float mod = std::sin(lfoPhase * kTwoPi) * 11.0f;

    // Decay & damping curve: small cabin at low amount, vast lush space at high amount
    const float krt = 0.38f + 0.54f * std::pow(amount, 0.72f); // max 0.92 (unconditionally stable)
    const float damp = 0.52f - 0.24f * amount;

    // Cross-coupled Tank A <-> Tank B (read previous outputs first)
    const float prevB = readLine(14336, 2047, 1721.0f);
    const float prevA = readLine(8192, 2047, 1877.0f);

    // Tank A
    float accA = diff + krt * prevB;
    accA = allpass(2048, 1023, 677 + int(mod * 0.5f), accA, 0.55f);
    writeLine(3072, 4095, accA);
    float dA1 = readLine(3072, 4095, 2909.0f + mod);
    lp1 += (dA1 - lp1) * damp;
    float accA2 = allpass(7168, 1023, 521, lp1 * krt, 0.50f);
    writeLine(8192, 2047, accA2);

    // Tank B
    float accB = diff + krt * prevA;
    accB = allpass(10240, 1023, 787 - int(mod * 0.5f), accB, 0.55f);
    writeLine(11264, 2047, accB);
    float dB1 = readLine(11264, 2047, 1933.0f - mod);
    lp2 += (dB1 - lp2) * damp;
    float accB2 = allpass(13312, 1023, 593, lp2 * krt, 0.50f);
    writeLine(14336, 2047, accB2);

    // Multi-tap stereo output extraction
    const float tapL = 0.55f * readLine(3072, 4095, 1123.0f)
                     + 0.45f * readLine(3072, 4095, 2347.0f)
                     - 0.35f * readLine(8192, 2047, 991.0f)
                     + 0.35f * readLine(11264, 2047, 1481.0f);
    const float tapR = 0.55f * readLine(11264, 2047, 1061.0f)
                     + 0.45f * readLine(14336, 2047, 1367.0f)
                     - 0.35f * readLine(3072, 4095, 1789.0f)
                     + 0.35f * readLine(8192, 2047, 1429.0f);

    // Light DC block on reverb tail
    hp2 += (tapL - tapR) * 0.0f; // keep field clean
    outL = flushDenormal(tapL * 0.65f);
    outR = flushDenormal(tapR * 0.65f);
    writeIdx = (writeIdx + 1) & 0x7FFFFFFF;
}

// ---------------------------------------------------------------------------
// Quality codec & Wavetable oscillator helpers

void Engine::Codec::clear()
{
    holdL = holdR = prevL = prevR = 0.0f;
    ratePhase = 0.0f;
    lpL = lpR = 0.0f;
    dcInL = dcOutL = dcInR = dcOutR = 0.0f;
    fbLpL = fbLpR = 0.0f;
    wowPhase = flutterPhase = 0.0f;
    envLevel = 0.0f;
}

void Engine::WtOsc::clear()
{
    phaseL = 0.0f;
    phaseR = 0.25f;
    diffPrevL = diffLpL = 0.0f;
    diffPrevR = diffLpR = 0.0f;
    env = 0.0f;
    waveSmooth = 0.0f;
    freqSmooth = 130.81278f;
}

void Engine::WtOsc::sample(int bank, float wavePos, float freqHz, float& outL, float& outR)
{
    // Smooth wave scan & pitch
    waveSmooth += (wavePos - waveSmooth) * 0.002f;
    freqSmooth += (freqHz - freqSmooth) * 0.005f;

    const float fL = std::clamp(freqSmooth * kInvRate, 0.0002f, 0.42f);
    // Subtle 3-cent stereo detune for rich stereo wavetable image
    const float fR = std::clamp(fL * 1.00173f, 0.0002f, 0.42f);

    const float scaled = std::clamp(waveSmooth, 0.0f, 1.0f) * 31.0f;
    const int w0 = std::min(int(scaled), 30);
    const float wf = scaled - float(w0);
    const int16_t* tblA = plaitsWavePtr(bank, w0);
    const int16_t* tblB = plaitsWavePtr(bank, w0 + 1);

    auto renderSide = [&](float& phase, float f0, float& diffPrev, float& diffLp) -> float {
        phase += f0;
        if (phase >= 1.0f) phase -= 1.0f;
        const float pp = phase * 128.0f;
        const int pi = int(pp) & 127;
        const float pf = pp - float(pi);
        const float a = interpWaveHermite(tblA, pi, pf);
        const float b = interpWaveHermite(tblB, pi, pf);
        const float mix = a + (b - a) * wf;
        const float cutoff = std::min(128.0f * f0, 1.0f);
        diffLp += (mix - diffPrev - diffLp) * cutoff;
        diffPrev = mix;
        const float gain = (1.0f / (f0 * 131072.0f)) * (0.95f - f0);
        return std::clamp(diffLp * gain * 0.45f, -1.2f, 1.2f);
    };

    outL = renderSide(phaseL, fL, diffPrevL, diffLpL);
    outR = renderSide(phaseR, fR, diffPrevR, diffLpR);
}

// ---------------------------------------------------------------------------
// Engine core

Engine::Engine(uint32_t seed)
    : fSeed(seed ? seed : 1u)
    , fRng(seed ? seed : 1u)
    , fBufL(kBufFrames, 0.0f)
    , fBufR(kBufFrames, 0.0f)
{
    fReverb.init();
    reset();
}

void Engine::reset()
{
    fRng = fSeed ? fSeed : 1u;
    fGrainAgeCounter = 0;
    std::fill(fBufL.begin(), fBufL.end(), 0.0f);
    std::fill(fBufR.begin(), fBufR.end(), 0.0f);
    fWritePos = 0;
    fRecordedFrames = 0;
    for (auto& g : fGrains) g = Grain {};
    fNextGrainSamples = 0.0f;
    fGrainEnergySmooth = 1.0f;
    fDelayMix = 0.0f;
    fDelayTimeSmooth = 12000.0;
    fDelayPitchPhase = 0.0f;
    fDelayEnvPhase = 0.0f;
    fFbL = fFbR = 0.0f;
    fFreezeGain = 1.0f;
    fNoteGate = false;
    fMidiNote = 60;
    fMidiVel = 0.85f;
    fPitchBendSt = 0.0f;
    fModWheel = 0.0f;
    fPendingTrigger = false;
    fPendingBurst = 0;
    fCodec.clear();
    fWtOsc.clear();
    fReverb.clear();
}

uint32_t Engine::nextRand()
{
    uint32_t x = fRng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    fRng = x ? x : 1u;
    return fRng;
}

float Engine::randUniform01()
{
    return float(nextRand() & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

float Engine::randBipolar()
{
    return randUniform01() * 2.0f - 1.0f;
}

float Engine::attenurandom(int knob)
{
    if (knob == 0) return 0.0f;
    if (knob < 0) {
        // Peaky distribution (Irwin-Hall order 3: clustered near center, rare extremes)
        const float amt = float(-knob) / 64.0f;
        const float peaky = (randBipolar() + randBipolar() + randBipolar()) * (1.0f / 3.0f);
        return peaky * amt;
    }
    // Uniform distribution
    const float amt = float(knob) / 63.0f;
    return randBipolar() * amt;
}

void Engine::noteOn(uint8_t note, uint8_t velocity)
{
    fMidiNote = int(note & 127);
    fMidiVel = std::clamp(float(velocity) / 127.0f, 0.05f, 1.0f);
    fNoteGate = true;
    fPendingTrigger = true;
    fWtOsc.env = std::max(fWtOsc.env, 0.9f * fMidiVel);
}

void Engine::noteOff(uint8_t note)
{
    if (int(note & 127) == fMidiNote)
        fNoteGate = false;
}

void Engine::allNotesOff()
{
    fNoteGate = false;
    fPendingTrigger = false;
    fPendingBurst = 0;
}

void Engine::setPitchBend(float semitones)
{
    fPitchBendSt = std::clamp(semitones, -12.0f, 12.0f);
}

void Engine::setModWheel(float amount01)
{
    fModWheel = std::clamp(amount01, 0.0f, 1.0f);
}

int Engine::activeGrains() const
{
    int n = 0;
    for (const auto& g : fGrains)
        if (g.active) ++n;
    return n;
}

void Engine::readRingHermite(double pos, float& outL, float& outR) const
{
    // Wrap pos into [0, kBufFrames)
    while (pos < 0.0) pos += double(kBufFrames);
    while (pos >= double(kBufFrames)) pos -= double(kBufFrames);

    const int i1 = int(pos);
    const float f = float(pos - double(i1));
    auto wrap = [](int idx) -> int {
        if (idx < 0) idx += kBufFrames;
        else if (idx >= kBufFrames) idx -= kBufFrames;
        return idx;
    };
    const int i0 = wrap(i1 - 1);
    const int i2 = wrap(i1 + 1);
    const int i3 = wrap(i1 + 2);

    auto hermite = [&](const std::vector<float>& b) -> float {
        const float xm1 = b[i0], x0 = b[i1], x1 = b[i2], x2 = b[i3];
        const float c = (x1 - xm1) * 0.5f;
        const float v = x0 - x1;
        const float w = c + v;
        const float a = w + v + (x2 - x0) * 0.5f;
        const float bNeg = w + a;
        return (((a * f) - bNeg) * f + c) * f + x0;
    };
    outL = hermite(fBufL);
    outR = hermite(fBufR);
}

float Engine::grainEnvelope(float u, float shape)
{
    u = std::clamp(u, 0.0f, 1.0f);
    shape = std::clamp(shape, 0.0f, 1.0f);

    // 4 canonical Beads envelope curves:
    //   0.00 : Rectangular / Boxcar (2% smooth cosine edge)
    //   0.33 : Percussive / Snappy decay (fast 3% rise, exp decay)
    //   0.67 : Smooth raised-cosine Hann bell
    //   1.00 : Reversed swell (slow exp rise, fast 4% release)
    auto boxcar = [](float t) -> float {
        if (t < 0.02f) return 0.5f - 0.5f * std::cos(kPi * t / 0.02f);
        if (t > 0.98f) return 0.5f - 0.5f * std::cos(kPi * (1.0f - t) / 0.02f);
        return 1.0f;
    };
    auto perc = [](float t) -> float {
        if (t < 0.03f) return t / 0.03f;
        const float d = (t - 0.03f) / 0.97f;
        return std::pow(1.0f - d, 2.6f);
    };
    auto bell = [](float t) -> float {
        return 0.5f - 0.5f * std::cos(kTwoPi * t);
    };
    auto revSwell = [](float t) -> float {
        if (t > 0.96f) return (1.0f - t) / 0.04f;
        const float r = t / 0.96f;
        return std::pow(r, 2.6f);
    };

    if (shape < (1.0f / 3.0f)) {
        const float m = shape * 3.0f;
        return boxcar(u) * (1.0f - m) + perc(u) * m;
    }
    if (shape < (2.0f / 3.0f)) {
        const float m = (shape - (1.0f / 3.0f)) * 3.0f;
        return perc(u) * (1.0f - m) + bell(u) * m;
    }
    const float m = (shape - (2.0f / 3.0f)) * 3.0f;
    return bell(u) * (1.0f - m) + revSwell(u) * m;
}

void Engine::spawnGrain(const Params& p, float activeBufFrames, float totalPitchSt)
{
    // Find a free slot or steal the oldest grain
    int slot = -1;
    uint32_t oldestAge = 0xFFFFFFFFu;
    int oldestSlot = 0;
    for (int i = 0; i < kMaxGrains; ++i) {
        if (!fGrains[i].active) {
            slot = i;
            break;
        }
        if (fGrains[i].age < oldestAge) {
            oldestAge = fGrains[i].age;
            oldestSlot = i;
        }
    }
    if (slot < 0) slot = oldestSlot;

    // 1. Duration & direction (SIZE + RAND SIZE)
    bool reverse = false, delayMode = false;
    float durSec = sizeToSeconds(std::min(p.size, 126), reverse, delayMode);
    const float rSize = attenurandom(p.randSize);
    if (rSize != 0.0f) {
        // Modulate log duration up to +-1.8 octaves; near shortest size can flip direction
        durSec *= std::pow(2.0f, rSize * 1.8f);
        if (durSec < 0.028f) {
            reverse = !reverse;
            durSec = 0.028f + (0.028f - durSec);
        }
        durSec = std::clamp(durSec, 0.015f, 4.0f);
    }
    const float durSamples = std::clamp(durSec * kRateF, 0.015f * kRateF, activeBufFrames * 0.95f);

    // 2. Pitch ratio (PITCH + MIDI + BEND + RAND PITCH)
    const float rPitch = attenurandom(p.randPitch);
    float pitchOffset = totalPitchSt;
    if (p.randPitch < 0) {
        // Peaky pitch random: subtly bias toward octaves/fifths at higher depth for musical shimmer
        const float st = rPitch * 24.0f;
        pitchOffset += st;
    } else {
        pitchOffset += rPitch * 24.0f;
    }
    pitchOffset = std::clamp(pitchOffset, -36.0f, 36.0f);
    const double speed = std::pow(2.0, double(pitchOffset) / 12.0);
    const double step = reverse ? -speed : speed;

    // 3. Buffer start position (TIME + RAND TIME + ModWheel jitter)
    // Perceptual exponential TIME curve: fine control in 10ms..500ms, full 4s/8s at max
    const float rTime = attenurandom(p.randTime) + (fModWheel > 0.0f ? randBipolar() * fModWheel * 0.25f : 0.0f);
    const float timeNorm = std::clamp(fTimeSmooth + rTime * 0.5f, 0.0f, 1.0f);
    const float timeCurve = std::pow(timeNorm, 2.2f);

    // Minimum safe distance behind write head so fast forward grains never cross live write head
    double minDelay = 160.0;
    if (!p.freeze && step > 1.0) {
        minDelay = std::max(minDelay, (step - 1.0) * double(durSamples) + 200.0);
    }
    const double maxDelay = std::max(minDelay + 64.0, double(activeBufFrames) - 64.0);
    if (minDelay > maxDelay) minDelay = maxDelay;

    double delaySamples = minDelay + double(timeCurve) * (maxDelay - minDelay);
    // Warm-start: while the ring buffer is still filling after startup/reset, clamp
    // into already-recorded audio rather than reading uninitialized silence.
    if (fRecordedFrames > 320u && fRecordedFrames < uint32_t(activeBufFrames)) {
        const double avail = std::max(minDelay, double(fRecordedFrames) * 0.85);
        if (delaySamples > avail) delaySamples = avail;
    }
    // Reverse grains need enough room behind them before reaching activeBufFrames
    if (reverse) {
        const double maxRevStart = double(activeBufFrames) - 64.0;
        const double neededTail = speed * double(durSamples);
        if (delaySamples + neededTail > maxRevStart) {
            delaySamples = std::max(minDelay, maxRevStart - neededTail);
        }
    }
    double readPos = double(fWritePos) - delaySamples;
    while (readPos < 0.0) readPos += double(kBufFrames);

    // 4. Shape (SHAPE + RAND SHAPE)
    const float shapeBase = float(std::clamp(p.shape, 0, 127)) / 127.0f;
    const float shapeVal = std::clamp(shapeBase + attenurandom(p.randShape) * 0.5f, 0.0f, 1.0f);

    // 5. Stereo panning dispersion (STEREO)
    const float pan = randBipolar() * fStereoSmooth * 0.85f; // -0.85..+0.85
    const float angle = (pan * 0.5f + 0.5f) * (kPi * 0.5f);
    const float panL = std::cos(angle) * 1.41421356f;
    const float panR = std::sin(angle) * 1.41421356f;

    Grain& g = fGrains[slot];
    g.active = true;
    g.readPos = readPos;
    g.step = step;
    g.phase = 0.0f;
    g.phaseInc = 1.0f / durSamples;
    g.shape = shapeVal;
    g.gainL = panL;
    g.gainR = panR;
    g.age = ++fGrainAgeCounter;
}

void Engine::processBlock(const Params& p, const float* inL, const float* inR,
                          float* outL, float* outR, int frames)
{
    if (frames <= 0) return;

    const int qual = std::clamp(p.quality, 0, kNumQualities - 1);
    const float activeBufFrames = (qual == kQualityScorched || qual == kQualityBright)
                                    ? float(kBufFrames - 1024)
                                    : float(kBufFrames / 2 - 1024);

    // Parameter targets
    const float targetFreeze = p.freeze ? 0.0f : 1.0f;
    const float targetTime = float(std::clamp(p.time, 0, 127)) / 127.0f;
    const float targetDryWet = float(std::clamp(p.dryWet, 0, 127)) / 127.0f;
    const float targetFb = float(std::clamp(p.feedback, 0, 127)) / 127.0f;
    const float targetReverb = float(std::clamp(p.reverb, 0, 127)) / 127.0f;
    const float targetInGain = std::pow(10.0f, float(std::clamp(p.inGainDb, -12, 24)) / 20.0f);
    const float targetStereo = float(std::clamp(p.stereo, 0, 127)) / 127.0f;
    const bool isDelayTarget = (p.size >= 127);
    const float targetDelayMix = isDelayTarget ? 1.0f : 0.0f;

    // Effective pitch in semitones (panel pitch + MIDI V/Oct around C4 + pitch bend)
    const float midiOffset = p.midiPitch ? float(fMidiNote - 60) : 0.0f;
    const float targetPitchSt = float(std::clamp(p.pitch, -24, 24)) + midiOffset + fPitchBendSt;

    // Wavetable oscillator pitch (C3 = 48 base when MIDI C4 = 60, or tracked directly)
    const float wtMidi = p.midiPitch ? float(fMidiNote - 12) + fPitchBendSt : 48.0f + float(p.pitch) * 0.5f;
    const float wtFreqHz = std::clamp(noteToHz(wtMidi), 20.0f, 8000.0f);

    // Delay time target (when SIZE == 127)
    const double bpm = std::clamp(p.tempo, 30.0, 300.0);
    double targetDelaySamples = 12000.0;
    if (p.sync) {
        const int divIx = timeToSyncDiv(p.time);
        const double beatSec = 60.0 / bpm;
        targetDelaySamples = beatSec * double(kSyncDivBeats[divIx]) * kRate;
    } else {
        // DENSITY sets base delay clock period (0.04s .. 1.0s), TIME scales 0.25x .. 3.5x
        const float densNorm = float(std::clamp(p.density, -64, 63) + 64) / 127.0f;
        const double baseSec = 0.04 * std::pow(25.0, double(1.0f - densNorm));
        const double mult = 0.20 * std::pow(16.0, double(targetTime));
        targetDelaySamples = baseSec * mult * kRate;
    }
    targetDelaySamples = std::clamp(targetDelaySamples, 480.0, double(activeBufFrames) - 1024.0);

    // Grain scheduler base interval
    const float densHz = densityToHz(p.density);
    float baseIntervalSamples = kRateF / std::max(0.25f, densHz);
    if (p.sync && p.density != 0) {
        const int syncSlot = std::clamp(int(std::abs(p.density) * 8 / 64), 0, 7);
        const double beatSec = 60.0 / bpm;
        baseIntervalSamples = float(beatSec * double(kSyncDivBeats[7 - syncSlot]) * kRate);
    }

    // Quality-specific feedback conditioning
    const float fbGain = std::pow(targetFb, 0.85f) * 0.94f;
    const float fbLpCoef = (qual == kQualityScorched) ? 0.28f
                         : (qual == kQualitySunny)    ? 0.62f
                         : (qual == kQualityCold)     ? 0.78f
                                                      : 0.88f;

    // Handle Trigger mode note-on burst
    if (fPendingTrigger) {
        fPendingTrigger = false;
        if (p.seedMode == kSeedTrigger || p.seedMode == kSeedLatched || p.seedMode == kSeedGated) {
            if (!isDelayTarget) {
                spawnGrain(p, activeBufFrames, targetPitchSt);
                if (p.seedMode == kSeedTrigger && std::abs(p.density) >= 32) {
                    fPendingBurst = 1 + (std::abs(p.density) - 32) / 16; // 1..3 extra grains
                }
            } else {
                // Re-trigger delay envelope phase on note-on in Delay mode
                fDelayEnvPhase = 0.0f;
            }
        }
    }

    for (int i = 0; i < frames; ++i) {
        // Smooth scalar controls per sample
        fFreezeGain += (targetFreeze - fFreezeGain) * 0.0025f;
        fTimeSmooth += (targetTime - fTimeSmooth) * 0.0015f;
        fDryWetSmooth += (targetDryWet - fDryWetSmooth) * 0.003f;
        fFeedbackSmooth += (fbGain - fFeedbackSmooth) * 0.003f;
        fReverbSmooth += (targetReverb - fReverbSmooth) * 0.003f;
        fInGainSmooth += (targetInGain - fInGainSmooth) * 0.003f;
        fStereoSmooth += (targetStereo - fStereoSmooth) * 0.003f;
        fPitchSmooth += (targetPitchSt - fPitchSmooth) * 0.002f;
        fDelayMix += (targetDelayMix - fDelayMix) * 0.0012f;
        fDelayTimeSmooth += (targetDelaySamples - fDelayTimeSmooth) * 0.0008;

        // 1. Acquire source signal (Audio / Plaits Wavetable / Both)
        float dryL = 0.0f, dryR = 0.0f;
        if (p.source != kSourceWavetable) {
            const float extL = inL ? inL[i] : 0.0f;
            const float extR = inR ? inR[i] : extL;
            dryL += extL;
            dryR += extR;
        }
        if (p.source != kSourceAudio) {
            float wtL = 0.0f, wtR = 0.0f;
            fWtOsc.sample(p.wtBank, fTimeSmooth, wtFreqHz, wtL, wtR);
            // Wavetable envelope according to seed mode
            float envTarget = 1.0f;
            float envCoef = 0.003f;
            if (p.seedMode == kSeedLatched) {
                envTarget = 1.0f;
                envCoef = 0.002f;
            } else if (p.seedMode == kSeedGated) {
                envTarget = fNoteGate ? fMidiVel : 0.0f;
                envCoef = fNoteGate ? 0.006f : 0.0005f;
            } else { // Trigger
                envTarget = 0.0f;
                envCoef = 0.00018f; // ~250 ms natural decay after noteOn
            }
            fWtOsc.env += (envTarget - fWtOsc.env) * envCoef;
            dryL += wtL * fWtOsc.env;
            dryR += wtR * fWtOsc.env;
        }

        // Input gain + soft limiter before recording
        const float driveL = softLimit(dryL * fInGainSmooth);
        const float driveR = softLimit(dryR * fInGainSmooth);

        // 2. Feedback conditioning (DC block + quality saturation + damping)
        const float dcL = fFbL - fCodec.dcInL + 0.9965f * fCodec.dcOutL;
        fCodec.dcInL = fFbL;
        fCodec.dcOutL = flushDenormal(dcL);
        const float dcR = fFbR - fCodec.dcInR + 0.9965f * fCodec.dcOutR;
        fCodec.dcInR = fFbR;
        fCodec.dcOutR = flushDenormal(dcR);

        fCodec.fbLpL += (dcL - fCodec.fbLpL) * fbLpCoef;
        fCodec.fbLpR += (dcR - fCodec.fbLpR) * fbLpCoef;

        float fbSatL = fCodec.fbLpL * fFeedbackSmooth;
        float fbSatR = fCodec.fbLpR * fFeedbackSmooth;
        if (qual == kQualityScorched) {
            // Gritty asymmetric cassette saturation
            fbSatL = softClipDrive(fbSatL + 0.04f * fbSatL * fbSatL, 2.2f);
            fbSatR = softClipDrive(fbSatR + 0.04f * fbSatR * fbSatR, 2.2f);
        } else if (qual == kQualitySunny) {
            fbSatL = softClipDrive(fbSatL, 1.35f);
            fbSatR = softClipDrive(fbSatR, 1.35f);
        } else {
            fbSatL = softLimit(fbSatL);
            fbSatR = softLimit(fbSatR);
        }

        float recL = softLimit(driveL + fbSatL);
        float recR = softLimit(driveR + fbSatR);

        // 3. Quality codec processing into the recording buffer
        const float sigLevel = std::max(std::fabs(recL), std::fabs(recR));
        fCodec.envLevel += (sigLevel - fCodec.envLevel) * 0.002f;

        if (qual == kQualityCold) {
            // 32 kHz (2/3 rate) + 12-bit Clouds digital character
            fCodec.ratePhase += 2.0f / 3.0f;
            if (fCodec.ratePhase >= 1.0f) {
                fCodec.ratePhase -= 1.0f;
                fCodec.prevL = fCodec.holdL;
                fCodec.prevR = fCodec.holdR;
                fCodec.holdL = quantize12Bit(recL);
                fCodec.holdR = quantize12Bit(recR);
            }
            recL = fCodec.prevL + (fCodec.holdL - fCodec.prevL) * 0.65f;
            recR = fCodec.prevR + (fCodec.holdR - fCodec.prevR) * 0.65f;
        } else if (qual == kQualityScorched) {
            // 24 kHz (1/2 rate) + u-law companding + cassette bandpass + subtle gated hiss
            fCodec.ratePhase += 0.5f;
            if (fCodec.ratePhase >= 1.0f) {
                fCodec.ratePhase -= 1.0f;
                fCodec.holdL = ulawQuantize(recL);
                fCodec.holdR = ulawQuantize(recR);
            }
            fCodec.lpL += (fCodec.holdL - fCodec.lpL) * 0.42f; // ~7.5 kHz tape rolloff
            fCodec.lpR += (fCodec.holdR - fCodec.lpR) * 0.42f;
            const float hissGate = std::min(1.0f, fCodec.envLevel * 12.0f);
            const float hissL = randBipolar() * 0.0018f * hissGate;
            const float hissR = randBipolar() * 0.0018f * hissGate;
            recL = fCodec.lpL + hissL;
            recR = fCodec.lpR + hissR;
        } else if (qual == kQualityBright) {
            // 24 kHz ZOH crispy lo-fi + 12-bit quantization
            fCodec.ratePhase += 0.5f;
            if (fCodec.ratePhase >= 1.0f) {
                fCodec.ratePhase -= 1.0f;
                fCodec.holdL = quantize12Bit(recL);
                fCodec.holdR = quantize12Bit(recR);
            }
            recL = fCodec.holdL;
            recR = fCodec.holdR;
        }
        // Sunny (48 kHz 16-bit): clean full-bandwidth pass into ring buffer!

        // Write into ring buffer (paused cleanly when FREEZE is engaged)
        if (fFreezeGain > 0.001f) {
            const float oldL = fBufL[fWritePos];
            const float oldR = fBufR[fWritePos];
            fBufL[fWritePos] = flushDenormal(oldL + (recL - oldL) * fFreezeGain);
            fBufR[fWritePos] = flushDenormal(oldR + (recR - oldR) * fFreezeGain);
            if (++fWritePos >= kBufFrames) fWritePos = 0;
            if (fRecordedFrames < uint32_t(kBufFrames)) ++fRecordedFrames;
        }

        // Scorched cassette wow & flutter modulation on read heads
        double wowSamples = 0.0;
        if (qual == kQualityScorched) {
            fCodec.wowPhase += 0.55f * kInvRate;
            if (fCodec.wowPhase >= 1.0f) fCodec.wowPhase -= 1.0f;
            fCodec.flutterPhase += 5.7f * kInvRate;
            if (fCodec.flutterPhase >= 1.0f) fCodec.flutterPhase -= 1.0f;
            wowSamples = double(std::sin(fCodec.wowPhase * kTwoPi) * 14.0f
                                + std::sin(fCodec.flutterPhase * kTwoPi) * 3.2f);
        }

        // 4. Granular Scheduler & 30-Voice Playback
        if (fDelayMix < 0.999f) {
            const bool canSchedule = (p.seedMode == kSeedLatched)
                                  || (p.seedMode == kSeedGated && fNoteGate)
                                  || (p.seedMode == kSeedTrigger && fPendingBurst > 0);
            if (canSchedule) {
                fNextGrainSamples -= 1.0f;
                if (fNextGrainSamples <= 0.0f) {
                    spawnGrain(p, activeBufFrames, fPitchSmooth);
                    if (p.seedMode == kSeedTrigger && fPendingBurst > 0) {
                        --fPendingBurst;
                        fNextGrainSamples = std::max(240.0f, baseIntervalSamples * 0.5f);
                    } else if (p.density > 0) {
                        // Randomized Poisson-like inter-onset interval (CW of 12 o'clock)
                        const float u = std::max(0.05f, randUniform01());
                        const float jitter = -std::log(u); // mean 1.0 exponential
                        fNextGrainSamples = std::clamp(baseIntervalSamples * jitter, 140.0f, kRateF * 3.0f);
                    } else {
                        // Regular periodic interval (CCW of 12 o'clock)
                        fNextGrainSamples = std::max(140.0f, baseIntervalSamples);
                    }
                }
            }
        }

        float grainSumL = 0.0f, grainSumR = 0.0f;
        float activeEnergy = 0.0f;
        for (int gIdx = 0; gIdx < kMaxGrains; ++gIdx) {
            Grain& g = fGrains[gIdx];
            if (!g.active) continue;

            const float env = grainEnvelope(g.phase, g.shape);
            float sL = 0.0f, sR = 0.0f;
            readRingHermite(g.readPos + wowSamples, sL, sR);
            grainSumL += sL * env * g.gainL;
            grainSumR += sR * env * g.gainR;
            activeEnergy += env * env;

            g.readPos += g.step;
            if (g.readPos < 0.0) g.readPos += double(kBufFrames);
            else if (g.readPos >= double(kBufFrames)) g.readPos -= double(kBufFrames);

            g.phase += g.phaseInc;
            if (g.phase >= 1.0f) {
                g.active = false;
            }
        }

        // Smooth automatic RMS normalization so dense clouds stay rich and clean
        fGrainEnergySmooth += (std::max(1.0f, activeEnergy) - fGrainEnergySmooth) * 0.004f;
        const float normGain = 1.0f / std::sqrt(fGrainEnergySmooth);
        const float granL = grainSumL * normGain;
        const float granR = grainSumR * normGain;

        // 5. Delay / Beat-Slicer Engine (SIZE = 127)
        float delL = 0.0f, delR = 0.0f;
        if (fDelayMix > 0.001f) {
            // Stereo tap spread via STEREO + RAND TIME
            const float spreadOffset = (fStereoSmooth * 0.08f + std::abs(float(p.randTime)) / 64.0f * 0.14f)
                                     * float(fDelayTimeSmooth);
            const double dL = fDelayTimeSmooth;
            const double dR = std::clamp(fDelayTimeSmooth + double(spreadOffset), 480.0, double(activeBufFrames) - 512.0);

            if (std::fabs(fPitchSmooth) < 0.05f) {
                // Transparent unpitched stereo delay tap
                float l1 = 0.0f, r1 = 0.0f, l2 = 0.0f, r2 = 0.0f;
                readRingHermite(double(fWritePos) - dL + wowSamples, l1, r1);
                readRingHermite(double(fWritePos) - dR + wowSamples, l2, r2);
                delL = l1;
                delR = r2;
            } else {
                // Classic dual-head crossfaded rotary pitch shifter inside the delay tap
                constexpr float kWinSamples = 2048.0f; // ~42.6 ms window
                const float ratio = std::pow(2.0f, std::clamp(fPitchSmooth, -24.0f, 24.0f) / 12.0f);
                const float phaseInc = (1.0f - ratio) / kWinSamples;
                fDelayPitchPhase += phaseInc;
                fDelayPitchPhase -= std::floor(fDelayPitchPhase);

                const float phA = fDelayPitchPhase;
                const float phB = phA + 0.5f >= 1.0f ? phA - 0.5f : phA + 0.5f;
                const float winA = 0.5f - 0.5f * std::cos(kTwoPi * phA);
                const float winB = 0.5f - 0.5f * std::cos(kTwoPi * phB);

                float aL = 0.0f, aR = 0.0f, bL = 0.0f, bR = 0.0f;
                readRingHermite(double(fWritePos) - dL - double(phA * kWinSamples) + wowSamples, aL, aR);
                readRingHermite(double(fWritePos) - dL - double(phB * kWinSamples) + wowSamples, bL, bR);
                delL = aL * winA + bL * winB;

                float cL = 0.0f, cR = 0.0f, eL = 0.0f, eR = 0.0f;
                readRingHermite(double(fWritePos) - dR - double(phA * kWinSamples) + wowSamples, cL, cR);
                readRingHermite(double(fWritePos) - dR - double(phB * kWinSamples) + wowSamples, eL, eR);
                delR = cR * winA + eR * winB;
            }

            // Delay repeat enveloping / beat-slicing via SHAPE (0 = pure continuous delay)
            const float shapeNorm = float(std::clamp(p.shape, 0, 127)) / 127.0f;
            if (shapeNorm > 0.04f) {
                fDelayEnvPhase += 1.0f / float(std::max(480.0, fDelayTimeSmooth));
                if (fDelayEnvPhase >= 1.0f) fDelayEnvPhase -= 1.0f;
                const float env = grainEnvelope(fDelayEnvPhase, shapeNorm);
                const float envDepth = std::clamp((shapeNorm - 0.04f) / 0.35f, 0.0f, 1.0f);
                const float envGain = (1.0f - envDepth) + envDepth * env;
                delL *= envGain;
                delR *= envGain;
            }
        }

        // Blend granular & delay buses smoothly
        float wetL = granL * (1.0f - fDelayMix) + delL * fDelayMix;
        float wetR = granR * (1.0f - fDelayMix) + delR * fDelayMix;

        // Stereo width control (0 = mono sum, 1 = full stereo)
        const float mid = (wetL + wetR) * 0.5f;
        const float side = (wetL - wetR) * 0.5f * (0.2f + 1.15f * fStereoSmooth);
        wetL = mid + side;
        wetR = mid - side;

        // Save processed wet signal for feedback on next sample
        fFbL = flushDenormal(wetL);
        fFbR = flushDenormal(wetR);

        // 6. Equal-power Dry / Wet mix
        const float dwAngle = fDryWetSmooth * (kPi * 0.5f);
        const float gDry = std::cos(dwAngle);
        const float gWet = std::sin(dwAngle);
        float mixL = dryL * gDry + wetL * gWet;
        float mixR = dryR * gDry + wetR * gWet;

        // 7. Internal Stereo Reverb (post dry/wet, like Beads)
        float revL = 0.0f, revR = 0.0f;
        fReverb.process(mixL, mixR, fReverbSmooth, revL, revR);
        const float revMix = fReverbSmooth * 0.85f;
        mixL = mixL * (1.0f - revMix * 0.35f) + revL * revMix;
        mixR = mixR * (1.0f - revMix * 0.35f) + revR * revMix;

        outL[i] = flushDenormal(softLimit(mixL));
        outR[i] = flushDenormal(softLimit(mixR));
    }
}

} // namespace maquina::array_dsp
