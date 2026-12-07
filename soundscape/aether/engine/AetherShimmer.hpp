// AetherShimmer.hpp - optional toggleable stereo shimmer reverb stage (clean-room
// C++17 4-channel Hadamard FDN with embedded feedback pitch shifter).
//
// Architecture:
//   - 2-stage per-channel early-reflection allpass diffusers (coprime lengths, g = -0.6)
//   - 4-channel Hadamard FDN with coprime power-of-prime delay lengths + subtle LFO
//   - Dual-tap Hann-windowed crossfading pitch shifter (-12..+12 st) inside the FDN loop
//   - 1-pole LP damping (900..8000 Hz via Tone) + 90 Hz HPF + soft-clip feedback safety
//   - True zero-CPU bypass when shimmer_on == false and the 30 ms fade reaches 0
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "AetherUnits.hpp"

namespace maquina::aether {

// Dual-tap Hann-windowed delay-line pitch shifter (zero clicks, configurable semitones)
class HannPitchShifter {
public:
    static constexpr int kBufSize = 8192;
    static constexpr int kBufMask = kBufSize - 1;
    static constexpr float kWinSamples = 3264.f; // ~68 ms at 48 kHz

    HannPitchShifter() : fBuf(kBufSize, 0.f) {}

    void reset()
    {
        std::fill(fBuf.begin(), fBuf.end(), 0.f);
        fWrite = 0;
        fPh = 0.f;
    }

    float process(float x, float semitones)
    {
        fBuf[fWrite] = x;
        const float ratio = std::pow(2.f, std::clamp(semitones, -12.f, 12.f) / 12.f);
        // Phase rate of read pointer relative to write pointer: (1 - ratio) / window
        fPh += (1.f - ratio) / kWinSamples;
        fPh -= std::floor(fPh);

        const float ph0 = fPh;
        float ph1 = fPh + 0.5f;
        if (ph1 >= 1.f) ph1 -= 1.f;

        const float d0 = 4.f + ph0 * kWinSamples;
        const float d1 = 4.f + ph1 * kWinSamples;

        // Constant-power half-sine crossfade windows (w0^2 + w1^2 = 1: zero tremolo in diffused tails)
        const float w0 = std::sin(kPi * ph0);
        const float w1 = std::sin(kPi * ph1);

        const float y = (readCubic(d0) * w0 + readCubic(d1) * w1) * 0.70710678f;
        fWrite = (fWrite + 1) & kBufMask;
        return y;
    }

private:
    std::vector<float> fBuf;
    int fWrite = 0;
    float fPh = 0.f;

    float readCubic(float delay) const
    {
        float pos = float(fWrite) - delay;
        while (pos < 0.f) pos += float(kBufSize);
        const int i1 = int(pos) & kBufMask;
        const int i0 = (i1 - 1) & kBufMask;
        const int i2 = (i1 + 1) & kBufMask;
        const int i3 = (i1 + 2) & kBufMask;
        const float t = pos - std::floor(pos);
        const float y0 = fBuf[i0], y1 = fBuf[i1], y2 = fBuf[i2], y3 = fBuf[i3];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }
};

class AetherShimmer {
public:
    static constexpr int kFdnSize = 32768;
    static constexpr int kFdnMask = kFdnSize - 1;
    static constexpr int kApSize = 2048;
    static constexpr int kApMask = kApSize - 1;

    AetherShimmer() : fFdn(4 * kFdnSize, 0.f), fAp(8 * kApSize, 0.f) {}

    void reset()
    {
        clearBuffers();
        fBypassEnv = 0.f;
        fActive = false;
    }

    // Process stereo block in-place. Zero CPU when on == false and fade has settled.
    // mix: [0, 1], pitchSemi: [-12, +12], decay: [0, 1], toneHz: [900, 8000]
    void processBlock(float* l, float* r, int n, bool on, float mix, float pitchSemi, float decay, float toneHz)
    {
        if (!on && !fActive) return; // True 0% CPU bypass

        if (on && !fActive) {
            clearBuffers();
            fActive = true;
        }

        const float targetEnv = on ? 1.f : 0.f;
        const float stepEnv = 1.f / (0.030f * kRateF); // 30 ms click-free toggle fade

        // 1-pole LP damping coefficient & 90 Hz HPF coefficient
        const float lpAlpha = 1.f - std::exp(-kTwoPi * std::clamp(toneHz, 400.f, 16000.f) / kRateF);
        const float hpAlpha = std::exp(-kTwoPi * 90.f / kRateF);
        // Hadamard feedback scaling (0.50..0.975, safe with softClip)
        const float fbGain = 0.50f + 0.475f * std::clamp(decay, 0.f, 1.f);
        // Pitch shifter injection inside branch 3 of the 4-ch Hadamard FDN (0.15..0.82)
        const float shiftAmt = 0.15f + 0.67f * std::clamp(mix, 0.f, 1.f);
        const float wetMix = std::clamp(mix, 0.f, 1.f);

        // Mutually coprime power-of-prime delay lengths (~50 ms, 65 ms, 137 ms, 232 ms at 48 kHz)
        static constexpr float kFdnLen[4] = { 2401.f, 3125.f, 6561.f, 11149.f };
        static constexpr int kApLen[4][2] = {
            { 729, 1331 },
            { 625, 1187 },
            { 521, 1093 },
            { 343, 977 },
        };

        for (int i = 0; i < n; ++i) {
            if (fBypassEnv < targetEnv) fBypassEnv = std::min(targetEnv, fBypassEnv + stepEnv);
            else if (fBypassEnv > targetEnv) fBypassEnv = std::max(targetEnv, fBypassEnv - stepEnv);

            const float dryL = l[i];
            const float dryR = r[i];

            fLfoPh += 0.23f / kRateF;
            if (fLfoPh >= 1.f) fLfoPh -= 1.f;

            // Read 4 FDN delay lines (with subtle LFO modulation to prevent metallic ringing)
            float tap[4];
            for (int c = 0; c < 4; ++c) {
                const float mod = std::sin(kTwoPi * (fLfoPh + 0.25f * float(c))) * 7.5f;
                tap[c] = readFdnLinear(c, kFdnLen[c] + mod);
            }

            // Branch 3 runs the dual-tap Hann pitch shifter inside the FDN feedback loop
            const float shifted = fShifter.process(tap[3], pitchSemi);
            const float lane3 = tap[3] * (1.f - shiftAmt) + shifted * shiftAmt;

            // Per-branch filtering: LP damping on branches 0, 2, 3; 90 Hz HPF on branch 1 & 3
            fLp[0] += (tap[0] - fLp[0]) * lpAlpha;
            fLp[2] += (tap[2] - fLp[2]) * lpAlpha;
            fLp[3] += (lane3 - fLp[3]) * lpAlpha;

            const float hp1 = hpAlpha * (fHpY[0] + tap[1] - fHpX[0]);
            fHpX[0] = tap[1];
            fHpY[0] = hp1;

            const float hp3 = hpAlpha * (fHpY[1] + fLp[3] - fHpX[1]);
            fHpX[1] = fLp[3];
            fHpY[1] = hp3;

            const float n0 = fLp[0];
            const float n1 = hp1;
            const float n2 = fLp[2];
            const float n3 = hp3;

            // 4x4 Hadamard feedback matrix (normalized by 0.5)
            const float h0 = 0.5f * (n0 + n1 + n2 + n3) * fbGain;
            const float h1 = 0.5f * (n0 - n1 + n2 - n3) * fbGain;
            const float h2 = 0.5f * (n0 + n1 - n2 - n3) * fbGain;
            const float h3 = 0.5f * (n0 - n1 - n2 + n3) * fbGain;

            // Inject stereo input + feedback through 2-stage early-reflection allpass per lane
            const float inLanes[4] = {
                dryL * 0.5f + h0,
                dryR * 0.5f + h1,
                (dryL * 0.35f - dryR * 0.25f) + h2,
                (dryR * 0.35f + dryL * 0.25f) + h3,
            };
            for (int c = 0; c < 4; ++c) {
                float v = runAp(c, 0, inLanes[c], kApLen[c][0], -0.60f);
                v = runAp(c, 1, v, kApLen[c][1], -0.58f);
                fFdn[size_t(c) * kFdnSize + size_t(fWrite)] = softClip(v);
            }
            fWrite = (fWrite + 1) & kFdnMask;

            // Stereo wet sum from the 4 Hadamard branches
            const float wetL = 0.55f * (n0 + n2 + 0.5f * n3);
            const float wetR = 0.55f * (n1 - n2 + 0.5f * n3);

            const float effMix = wetMix * fBypassEnv;
            l[i] = dryL * (1.f - 0.45f * effMix) + wetL * effMix;
            r[i] = dryR * (1.f - 0.45f * effMix) + wetR * effMix;
        }

        if (!on && fBypassEnv <= 0.f) {
            fActive = false;
        }
    }

private:
    std::vector<float> fFdn;
    int fWrite = 0;
    std::vector<float> fAp;
    int fApWrite[4][2] = {};
    float fLp[4] = {};
    float fHpX[2] = {}, fHpY[2] = {};
    float fLfoPh = 0.f;
    HannPitchShifter fShifter;
    float fBypassEnv = 0.f;
    bool fActive = false;

    void clearBuffers()
    {
        std::fill(fFdn.begin(), fFdn.end(), 0.f);
        std::fill(fAp.begin(), fAp.end(), 0.f);
        for (int c = 0; c < 4; ++c) {
            for (int s = 0; s < 2; ++s) fApWrite[c][s] = 0;
            fLp[c] = 0.f;
        }
        fHpX[0] = fHpX[1] = fHpY[0] = fHpY[1] = 0.f;
        fWrite = 0;
        fLfoPh = 0.f;
        fShifter.reset();
    }

    float runAp(int c, int s, float x, int len, float g)
    {
        float* buf = fAp.data() + size_t(c * 2 + s) * kApSize;
        const int w = fApWrite[c][s];
        const int r = (w - len) & kApMask;
        const float d = buf[r];
        const float v = x - g * d;
        buf[w] = v;
        fApWrite[c][s] = (w + 1) & kApMask;
        return d + g * v;
    }

    float readFdnLinear(int c, float delay) const
    {
        const float* buf = fFdn.data() + size_t(c) * kFdnSize;
        float pos = float(fWrite) - delay;
        while (pos < 0.f) pos += float(kFdnSize);
        const int i0 = int(pos) & kFdnMask;
        const int i1 = (i0 + 1) & kFdnMask;
        const float frac = pos - std::floor(pos);
        return buf[i0] + (buf[i1] - buf[i0]) * frac;
    }
};

} // namespace maquina::aether
