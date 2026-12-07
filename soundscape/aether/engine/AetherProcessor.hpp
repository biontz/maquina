// AetherProcessor.hpp - stereo delay-to-reverb network with embedded Hilbert SSB
// frequency shifter, supporting Chamber Metallic (Householder FDN) and Diffuse
// (modulated Hadamard FDN) structures plus BBD Taps.
//
// Controls:
//   TIME: root delay length scaling (ms or tempo-synced)
//   FORM: diffusion depth & density (sparse rhythmic taps -> smeared reverb)
//   SEED: deterministic spread of delay tap ratios & notch spacing (0..127)
//   CELL: bipolar Hilbert frequency shift in Hz (-250..+250 Hz, fine near 0)
//   FEED: bipolar (-1..+1): 0 = neutral; CCW = shifter-only feedback/output,
//         CW = blended raw + shifted feedback for moving multi-notch comb sweeps
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "AetherUnits.hpp"

namespace maquina::aether {

// 6th-order IIR Hilbert transform pair (Olli Niemitalo's classic 12-pole design:
// flat 90° phase difference across ~20 Hz .. 20 kHz at 48 kHz, ultra-light on CPU)
class HilbertShifter {
public:
    void reset()
    {
        for (int i = 0; i < 4; ++i) {
            fX1a[i] = fX2a[i] = fY1a[i] = fY2a[i] = 0.f;
            fX1b[i] = fX2b[i] = fY1b[i] = fY2b[i] = 0.f;
        }
        fDelay1 = 0.f;
        fCos = 1.f;
        fSin = 0.f;
    }

    float process(float x, float shiftHz)
    {
        // Allpass branch A (in-phase after 1-sample delay)
        static constexpr float kA[4] = { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f };
        // Allpass branch B (90° quadrature)
        static constexpr float kB[4] = { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };

        float a = x;
        for (int i = 0; i < 4; ++i) {
            const float y = kA[i] * (a - fY2a[i]) + fX2a[i];
            fX2a[i] = fX1a[i];
            fX1a[i] = a;
            fY2a[i] = fY1a[i];
            fY1a[i] = y;
            a = y;
        }
        const float re = fDelay1;
        fDelay1 = a;

        float b = x;
        for (int i = 0; i < 4; ++i) {
            const float y = kB[i] * (b - fY2b[i]) + fX2b[i];
            fX2b[i] = fX1b[i];
            fX1b[i] = b;
            fY2b[i] = fY1b[i];
            fY1b[i] = y;
            b = y;
        }
        const float im = b;

        if (std::fabs(shiftHz) < 1e-4f) return re;

        // Quadrature oscillator (renormalized)
        const float w = kTwoPi * shiftHz / kRateF;
        const float cw = std::cos(w);
        const float sw = std::sin(w);
        const float nCos = fCos * cw - fSin * sw;
        const float nSin = fSin * cw + fCos * sw;
        const float invR = 1.f / std::sqrt(nCos * nCos + nSin * nSin + 1e-12f);
        fCos = nCos * invR;
        fSin = nSin * invR;

        // Single-sideband modulation: cos(wt)*Re - sin(wt)*Im
        return re * fCos - im * fSin;
    }

private:
    float fX1a[4] = {}, fX2a[4] = {}, fY1a[4] = {}, fY2a[4] = {};
    float fX1b[4] = {}, fX2b[4] = {}, fY1b[4] = {}, fY2b[4] = {};
    float fDelay1 = 0.f;
    float fCos = 1.f, fSin = 0.f;
};

class AetherProcessor {
public:
    static constexpr int kMaxDelay = 1 << 17; // 131072 samples (~2.73 s at 48 kHz)
    static constexpr int kDelayMask = kMaxDelay - 1;
    static constexpr int kApMax = 4096;
    static constexpr int kApMask = kApMax - 1;

    AetherProcessor() : fDelay(4 * kMaxDelay, 0.f), fApBuf(4 * kApMax, 0.f) {}

    void reset()
    {
        std::fill(fDelay.begin(), fDelay.end(), 0.f);
        std::fill(fApBuf.begin(), fApBuf.end(), 0.f);
        for (int c = 0; c < 4; ++c) {
            fDamp[c] = 0.f;
            fDcX[c] = fDcY[c] = 0.f;
            fDelaySm[c] = 2400.f;
            fLastTapLevel[c] = 0.f;
        }
        for (int c = 0; c < 2; ++c) {
            for (int s = 0; s < 2; ++s) fApWrite[c][s] = 0;
            fShift[c].reset();
            fBbdLp1[c] = fBbdLp2[c] = 0.f;
        }
        fWrite = 0;
        fModPh = 0.f;
        fLastSeed = -1;
        updateSeed(0);
    }

    // Read-only tap levels for Aether FX OLED visualization
    void tapLevels(float out[4]) const
    {
        for (int c = 0; c < 4; ++c) out[c] = fLastTapLevel[c];
    }

    // Process one stereo sample through the Processor (outputs wet signal only; Engine handles MIX)
    // mode: Chamber (metallic Householder), Diffuse (modulated Hadamard), or BbdTaps
    // timeSec: root delay scaling (0.002 .. 1.5 s)
    // form: [0, 1] diffusion & density
    // seed: 0..127 tap spread randomization
    // cellHz: bipolar Hilbert frequency shift in Hz
    // feed: [-1, +1] bipolar feedback + shifter/comb routing
    // audioModTap: optional audio-rate delay modulation from Generator Algo 1 (FUSE CCW)
    void processSample(ProcMode mode, float inL, float inR, float timeSec, float form, int seed,
                       float cellHz, float feed, float audioModTap, float& wetL, float& wetR)
    {
        if (seed != fLastSeed) updateSeed(seed);

        if (mode == ProcMode::BbdTaps) {
            processBbdTaps(inL, inR, timeSec, form, seed, cellHz, feed, audioModTap, wetL, wetR);
            return;
        }

        const bool diffuse = (mode == ProcMode::Diffuse);

        // 1. Input diffusion (2 stereo allpass diffusers scaled by FORM)
        const float apGain = (diffuse ? 0.62f : 0.46f) * std::clamp(form, 0.f, 1.f);
        float dL = inL;
        float dR = inR;
        if (apGain > 0.005f) {
            dL = runAllpass(0, 0, dL, fApLen[0], apGain);
            dL = runAllpass(0, 1, dL, fApLen[1], apGain * 0.92f);
            dR = runAllpass(1, 0, dR, fApLen[2], apGain);
            dR = runAllpass(1, 1, dR, fApLen[3], apGain * 0.92f);
        }

        // 2. Slow internal modulation in Diffuse (and subtle motion in Chamber)
        fModPh += (diffuse ? 0.37f : 0.14f) / kRateF;
        if (fModPh >= 1.f) fModPh -= 1.f;
        const float modDepth = (diffuse ? 16.f : 3.5f) * (0.25f + 0.75f * form);

        // 3. Target delay lengths for 4 FDN lanes
        const float baseSamples = std::clamp(timeSec * kRateF, 64.f, float(kMaxDelay - 256));
        const float modeScale = diffuse ? 1.15f : 0.72f;
        float tap[4];
        for (int c = 0; c < 4; ++c) {
            const float target = std::clamp(baseSamples * modeScale * fTapRatio[c], 48.f, float(kMaxDelay - 256));
            // Smooth delay-time glide (~25 ms) so TIME & SEED sweeps sound organic, never crackly
            fDelaySm[c] += (target - fDelaySm[c]) * (1.f / (0.025f * kRateF));
            const float lfo = std::sin(kTwoPi * (fModPh + 0.25f * float(c))) * modDepth;
            const float aMod = audioModTap * 28.f * ((c & 1) ? -1.f : 1.f);
            const float dLen = std::clamp(fDelaySm[c] + lfo + aMod, 24.f, float(kMaxDelay - 8));
            tap[c] = readDelayCubic(c, dLen);
            fLastTapLevel[c] = fLastTapLevel[c] * 0.9992f + std::fabs(tap[c]) * 0.0008f;
        }

        // 4. Embedded Stereo Frequency Shifter (CELL) on FDN sum
        const float rawL = 0.5f * (tap[0] + tap[2]);
        const float rawR = 0.5f * (tap[1] + tap[3]);
        const float shL = fShift[0].process(rawL, cellHz);
        const float shR = fShift[1].process(rawR, cellHz * 1.004f); // tiny stereo offset for width

        // 5. FEED polarity:
        //    |feed| controls feedback gain (0..0.94, safe with softClip + DC block).
        //    CCW (feed < 0): output & feedback take the frequency-shifted signal directly.
        //    CW  (feed > 0): blends raw + shifted for pronounced moving multi-notch comb sweeps.
        const float absFeed = std::clamp(std::fabs(feed), 0.f, 1.f);
        const float fbGain = std::pow(absFeed, 0.78f) * (diffuse ? 0.93f : 0.91f);
        const bool combBlend = (feed >= 0.f);

        const float shiftActive = std::min(std::fabs(cellHz) / 0.25f, 1.f);
        float outL = rawL, outR = rawR;
        if (shiftActive > 0.001f) {
            if (combBlend) {
                // CW: blend shifted + raw for moving multi-notch comb filtering
                const float b = 0.55f * shiftActive;
                outL = rawL * (1.f - 0.35f * b) + shL * b;
                outR = rawR * (1.f - 0.35f * b) + shR * b;
            } else {
                // CCW: take frequency shifter output directly
                outL = rawL * (1.f - shiftActive) + shL * shiftActive;
                outR = rawR * (1.f - shiftActive) + shR * shiftActive;
            }
        }

        // 6. Feedback Matrix:
        //    FORM morphs cross-coupling from sparse parallel echoes (0) -> full dense FDN (1).
        float fb[4];
        const float t0 = tap[0], t1 = tap[1], t2 = tap[2], t3 = tap[3];
        if (diffuse) {
            // 4x4 Hadamard (normalized by 0.5)
            const float h0 = 0.5f * (t0 + t1 + t2 + t3);
            const float h1 = 0.5f * (t0 - t1 + t2 - t3);
            const float h2 = 0.5f * (t0 + t1 - t2 - t3);
            const float h3 = 0.5f * (t0 - t1 - t2 + t3);
            const float dens = 0.20f + 0.80f * form;
            fb[0] = t0 * (1.f - dens) + h0 * dens;
            fb[1] = t1 * (1.f - dens) + h1 * dens;
            fb[2] = t2 * (1.f - dens) + h2 * dens;
            fb[3] = t3 * (1.f - dens) + h3 * dens;
        } else {
            // Chamber Metallic: 4x4 Householder reflection (I - 0.5 * 1*1^T)
            const float avg = 0.5f * (t0 + t1 + t2 + t3);
            const float dens = 0.15f + 0.85f * form;
            fb[0] = t0 * (1.f - dens) + (t0 - avg) * dens;
            fb[1] = t1 * (1.f - dens) + (t1 - avg) * dens;
            fb[2] = t2 * (1.f - dens) + (t2 - avg) * dens;
            fb[3] = t3 * (1.f - dens) + (t3 - avg) * dens;
        }

        // Inject frequency-shifted energy into the feedback loop for spiraling barber-pole / metallic sweeps
        const float shFbAmt = shiftActive * (combBlend ? 0.45f : 0.72f);
        fb[0] = fb[0] * (1.f - shFbAmt) + shL * shFbAmt;
        fb[1] = fb[1] * (1.f - shFbAmt) + shR * shFbAmt;
        fb[2] = fb[2] * (1.f - shFbAmt) - shL * shFbAmt * 0.85f;
        fb[3] = fb[3] * (1.f - shFbAmt) - shR * shFbAmt * 0.85f;

        // 7. Damping + DC blocking + soft saturation + write into FDN delay lines
        const float dampCoeff = diffuse ? (0.32f + 0.42f * (1.f - form)) : (0.14f + 0.24f * (1.f - form));
        const float inLane[4] = { dL * 0.72f, dR * 0.72f, dL * 0.55f - dR * 0.35f, dR * 0.55f - dL * 0.35f };
        for (int c = 0; c < 4; ++c) {
            float x = fb[c] * fbGain;
            // 1-pole LP damping
            fDamp[c] += (x - fDamp[c]) * (1.f - dampCoeff);
            // 15 Hz DC blocker
            const float dc = fDamp[c] - fDcX[c] + 0.998f * fDcY[c];
            fDcX[c] = fDamp[c];
            fDcY[c] = dc;
            // Soft-clip feedback to keep extreme FEED 100% bounded & musical
            fDelay[size_t(c) * kMaxDelay + size_t(fWrite)] = softClip(inLane[c] + dc);
        }
        fWrite = (fWrite + 1) & kDelayMask;

        wetL = outL;
        wetR = outR;
    }

private:
    std::vector<float> fDelay;
    int fWrite = 0;
    float fDamp[4] = {};
    float fDcX[4] = {}, fDcY[4] = {};
    float fDelaySm[4] = { 2400.f, 3100.f, 4200.f, 5500.f };
    float fTapRatio[4] = { 0.59f, 0.79f, 1.0f, 1.31f };
    float fLastTapLevel[4] = {};

    std::vector<float> fApBuf;
    int fApWrite[2][2] = {};
    int fApLen[4] = { 347, 733, 419, 829 };

    HilbertShifter fShift[2];
    float fBbdLp1[2] = {}, fBbdLp2[2] = {};
    float fModPh = 0.f;
    int fLastSeed = -1;

    // 4-Tap Vintage Analog BBD Delay (MN3005 clock-dependent 2-pole LP, 8 SEED patterns,
    // FORM tap cascade + vibrato + compander warmth, FEED CW parallel / CCW ping-pong)
    void processBbdTaps(float inL, float inR, float timeSec, float form, int seed,
                        float cellHz, float feed, float audioModTap, float& wetL, float& wetR)
    {
        static constexpr float kBbdTap[8][4] = {
            { 0.25f,  0.50f,  0.75f,  1.00f  }, // 0: Classic 4-tap rhythmic cascade
            { 0.375f, 0.75f,  1.00f,  1.50f  }, // 1: Dotted-8th ping-pong
            { 0.333f, 0.667f, 1.00f,  1.333f }, // 2: Triplet bounce
            { 0.382f, 0.618f, 1.00f,  1.618f }, // 3: Golden-ratio ambient smear
            { 0.20f,  0.53f,  0.87f,  1.21f  }, // 4: Wide stereo stagger
            { 0.16f,  0.36f,  0.64f,  1.00f  }, // 5: Accelerating gallop
            { 0.50f,  1.00f,  0.50f,  1.00f  }, // 6: Sparse dub dual-tap
            { 0.12f,  0.27f,  0.44f,  0.68f  }, // 7: Dense BBD chorus-slap
        };
        const int pat = std::clamp((seed * 8) / 128, 0, 7);
        const float f = std::clamp(form, 0.f, 1.f);

        // Smooth 35 ms analog BBD clock glide when TIME moves live
        const float baseTarget = std::clamp(timeSec * kRateF, 96.f, float(kMaxDelay - 256) / 1.65f);
        fDelaySm[0] += (baseTarget - fDelaySm[0]) * (1.f / (0.035f * kRateF));
        const float base = fDelaySm[0];

        // Deluxe Memory Man-style BBD clock vibrato scaled by FORM
        fModPh += (0.55f + 1.85f * f) / kRateF;
        if (fModPh >= 1.f) fModPh -= 1.f;
        const float vibL = std::sin(kTwoPi * fModPh) * (1.5f + 22.f * f * f);
        const float vibR = std::sin(kTwoPi * (fModPh + 0.27f)) * (1.5f + 22.f * f * f);
        const float aMod = audioModTap * 28.f;

        // Read 4 musical stereo taps from BBD lanes 0 (L) and 1 (R)
        static constexpr float kPanL[4] = { 0.86f, 0.24f, 0.76f, 0.38f };
        static constexpr float kPanR[4] = { 0.14f, 0.76f, 0.24f, 0.62f };
        const float tapW[4] = { 0.20f + 0.65f * f, 0.30f + 0.62f * f, 0.45f + 0.55f * f, 1.0f };

        float sumL = 0.f, sumR = 0.f, normW = 0.f;
        float mainL = 0.f, mainR = 0.f;
        for (int t = 0; t < 4; ++t) {
            const float dL = std::clamp(base * kBbdTap[pat][t] + vibL + aMod, 24.f, float(kMaxDelay - 8));
            const float dR = std::clamp(base * kBbdTap[pat][t] * (1.f + 0.014f * (0.3f + f)) + vibR - aMod,
                                        24.f, float(kMaxDelay - 8));
            const float sL = readDelayCubic(0, dL);
            const float sR = readDelayCubic(1, dR);
            fLastTapLevel[t] = fLastTapLevel[t] * 0.9992f + 0.5f * (std::fabs(sL) + std::fabs(sR)) * 0.0008f;
            sumL += (sL * kPanL[t] + sR * (1.f - kPanL[t])) * tapW[t];
            sumR += (sR * kPanR[t] + sL * (1.f - kPanR[t])) * tapW[t];
            normW += tapW[t];
            if (t == 3) { mainL = sL; mainR = sR; }
        }
        const float invN = 1.35f / std::max(normW, 1.f);
        float outL = sumL * invN;
        float outR = sumR * invN;

        // Embedded Hilbert Frequency Shifter inside BBD wet/feedback loop when CELL != 0
        const float shL = fShift[0].process(mainL, cellHz);
        const float shR = fShift[1].process(mainR, cellHz * 1.004f);
        const float shiftActive = std::min(std::fabs(cellHz) / 0.25f, 1.f);
        if (shiftActive > 0.001f) {
            outL = outL * (1.f - 0.55f * shiftActive) + shL * (0.65f * shiftActive);
            outR = outR * (1.f - 0.55f * shiftActive) + shR * (0.65f * shiftActive);
        }

        // Bipolar FEED: CW = Stereo Parallel BBD; CCW = Stereo Ping-Pong BBD (L <-> R)!
        const float absFeed = std::clamp(std::fabs(feed), 0.f, 1.f);
        const float fbGain = std::pow(absFeed, 0.78f) * 0.94f;
        const bool pingPong = (feed < 0.f);

        const float fbSrcL = mainL * (1.f - 0.65f * shiftActive) + shL * (0.65f * shiftActive);
        const float fbSrcR = mainR * (1.f - 0.65f * shiftActive) + shR * (0.65f * shiftActive);

        // Clock-dependent 2-pole BBD anti-aliasing LP: longer delay = slower BBD clock = darker repeats!
        const float bbdCutHz = std::clamp((9500.f / (1.f + 4.8f * timeSec)) * (1.f - 0.58f * f), 850.f, 9200.f);
        const float lpA = 1.f - std::exp(-kTwoPi * bbdCutHz / kRateF);
        const float compDrive = 1.05f + 0.55f * f;

        float inWrite[2];
        if (pingPong) {
            const float monoIn = 0.65f * (inL + inR);
            inWrite[0] = monoIn + fbSrcR * fbGain;
            inWrite[1] = fbSrcL * fbGain;
        } else {
            inWrite[0] = inL + (fbSrcL * 0.88f + fbSrcR * 0.12f) * fbGain;
            inWrite[1] = inR + (fbSrcR * 0.88f + fbSrcL * 0.12f) * fbGain;
        }

        for (int c = 0; c < 2; ++c) {
            // 2-pole BBD clock anti-aliasing lowpass + 15 Hz DC block + analog compander soft-clip
            fBbdLp1[c] += (inWrite[c] - fBbdLp1[c]) * lpA;
            fBbdLp2[c] += (fBbdLp1[c] - fBbdLp2[c]) * lpA;
            const float dc = fBbdLp2[c] - fDcX[c] + 0.998f * fDcY[c];
            fDcX[c] = fBbdLp2[c];
            fDcY[c] = dc;
            fDelay[size_t(c) * kMaxDelay + size_t(fWrite)] = softClip(dc * compDrive) / std::max(1.f, 0.85f * compDrive);
        }
        fWrite = (fWrite + 1) & kDelayMask;

        wetL = outL;
        wetR = outR;
    }

    static uint32_t hashSeed(uint32_t x)
    {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return x;
    }

    void updateSeed(int seed)
    {
        fLastSeed = seed;
        const uint32_t s = uint32_t(std::clamp(seed, 0, 127));
        // Deterministic prime-inspired tap spread ratios (0.42 .. 1.75)
        static constexpr float kBaseRatio[4] = { 0.53f, 0.79f, 1.07f, 1.43f };
        for (int c = 0; c < 4; ++c) {
            const float r = float(hashSeed(s * 17u + uint32_t(c) * 131u + 1u) & 0xFFFFu) / 65535.f;
            fTapRatio[c] = kBaseRatio[c] * (0.78f + 0.44f * r);
        }
        // Deterministic allpass lengths (220..1600 samples) for SEED notch/diffusion variety
        static constexpr int kBaseAp[4] = { 347, 733, 419, 829 };
        for (int i = 0; i < 4; ++i) {
            const float r = float(hashSeed(s * 31u + uint32_t(i) * 97u + 53u) & 0xFFFFu) / 65535.f;
            fApLen[i] = std::clamp(int(float(kBaseAp[i]) * (0.65f + 0.75f * r)), 180, kApMax - 16);
        }
    }

    float runAllpass(int ch, int stage, float x, int len, float g)
    {
        float* buf = fApBuf.data() + size_t(ch * 2 + stage) * kApMax;
        const int w = fApWrite[ch][stage];
        const int r = (w - len) & kApMask;
        const float d = buf[r];
        const float v = x + g * d;
        buf[w] = v;
        fApWrite[ch][stage] = (w + 1) & kApMask;
        return d - g * v;
    }

    float readDelayCubic(int c, float delaySamples) const
    {
        const float* buf = fDelay.data() + size_t(c) * kMaxDelay;
        float pos = float(fWrite) - delaySamples;
        while (pos < 0.f) pos += float(kMaxDelay);
        const int i1 = int(pos) & kDelayMask;
        const int i0 = (i1 - 1) & kDelayMask;
        const int i2 = (i1 + 1) & kDelayMask;
        const int i3 = (i1 + 2) & kDelayMask;
        const float t = pos - std::floor(pos);
        const float y0 = buf[i0], y1 = buf[i1], y2 = buf[i2], y3 = buf[i3];
        // Hermite 4-point interpolation
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }
};

} // namespace maquina::aether
