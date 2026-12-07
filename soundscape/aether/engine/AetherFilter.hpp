// AetherFilter.hpp - FUSE pre-stage (stereo BBD-style chorus / saturation drive)
// and FIELD DJ-style 24 dB/oct dual-mode SVF filter (LP <-> Neutral <-> HP).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "AetherUnits.hpp"

namespace maquina::aether {

class AetherFilter {
public:
    void reset()
    {
        for (int c = 0; c < 2; ++c) {
            std::fill(fChorusBuf[c], fChorusBuf[c] + kChorusMask + 1, 0.f);
            for (int s = 0; s < 2; ++s) fLp[c][s] = fBp[c][s] = 0.f;
        }
        fChorusWrite = 0;
        fChorusPh = 0.f;
    }

    // fuse in [-1, 1]: CCW = stereo chorus mix, CW = saturation / resonance boost
    // field in [-1, 1]: -1..0 = 24 dB LP, 0 = flat bypass, 0..+1 = 24 dB HP
    // allowChorus: false when algo uses FUSE CCW for audio-rate delay mod instead
    void process(float& l, float& r, float fuse, float field, bool allowChorus, bool algoResoBoost)
    {
        // 1. FUSE pre-stage: CCW stereo chorus, CW warm saturation
        const float chorusAmt = allowChorus ? std::clamp(-fuse, 0.f, 1.f) : 0.f;
        const float driveAmt = std::clamp(fuse, 0.f, 1.f);

        fChorusBuf[0][fChorusWrite] = l;
        fChorusBuf[1][fChorusWrite] = r;
        if (chorusAmt > 0.002f) {
            fChorusPh += 0.42f / kRateF;
            if (fChorusPh >= 1.f) fChorusPh -= 1.f;
            const float s0 = std::sin(kTwoPi * fChorusPh);
            const float s1 = std::cos(kTwoPi * fChorusPh);
            // 2 staggered modulated taps per channel (7..19 ms)
            const float dL = 0.011f * kRateF + 0.0045f * kRateF * s0;
            const float dR = 0.013f * kRateF + 0.0045f * kRateF * s1;
            const float cL = readChorus(0, dL);
            const float cR = readChorus(1, dR);
            const float wet = 0.55f * chorusAmt;
            l = l * (1.f - 0.35f * wet) + cL * wet;
            r = r * (1.f - 0.35f * wet) + cR * wet;
        }
        fChorusWrite = (fChorusWrite + 1) & kChorusMask;

        if (driveAmt > 0.002f) {
            const float g = 1.f + 2.8f * driveAmt;
            const float norm = 1.f / (1.f + 0.45f * driveAmt);
            l = softClip(l * g) * norm;
            r = softClip(r * g) * norm;
        }

        // 2. FIELD DJ filter (cascaded 2x12 dB Chamberlin/TPT SVF = 24 dB/oct)
        const float absF = std::fabs(field);
        if (absF < 0.003f) {
            // Smoothly decay filter states toward pass-through to avoid switch pops
            for (int c = 0; c < 2; ++c) {
                for (int s = 0; s < 2; ++s) {
                    fLp[c][s] *= 0.99f;
                    fBp[c][s] *= 0.99f;
                }
            }
            return;
        }

        const float fc = std::clamp(fieldCutoffHz(field), 20.f, 18500.f);
        const float g = std::tan(kPi * fc / kRateF);
        // Subtle musical resonance that opens up when FUSE CW is boosted on resonant algos
        const float reso = 0.15f + (algoResoBoost ? 0.58f * driveAmt : 0.22f * driveAmt);
        const float k = 2.f - 1.75f * std::clamp(reso, 0.f, 0.88f);
        const float a1 = 1.f / (1.f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const bool isHp = field > 0.f;
        // Crossfade smoothly near 0 (|field| in 0..0.06) so neutral 12:00 is click-free
        const float blend = std::min(absF / 0.06f, 1.f);

        float in[2] = { l, r };
        float out[2] = { l, r };
        for (int c = 0; c < 2; ++c) {
            float x = in[c];
            for (int s = 0; s < 2; ++s) {
                const float v3 = x - fLp[c][s];
                const float v1 = a1 * fBp[c][s] + a2 * v3;
                const float v2 = fLp[c][s] + a2 * fBp[c][s] + a3 * v3;
                fBp[c][s] = 2.f * v1 - fBp[c][s];
                fLp[c][s] = 2.f * v2 - fLp[c][s];
                const float hp = x - k * v1 - v2;
                x = isHp ? hp : v2;
            }
            out[c] = in[c] + (x - in[c]) * blend;
        }
        l = out[0];
        r = out[1];
    }

private:
    static constexpr int kChorusMask = 2047; // ~42 ms at 48 kHz
    float fChorusBuf[2][kChorusMask + 1] = {};
    int fChorusWrite = 0;
    float fChorusPh = 0.f;

    // 2 channels x 2 cascaded TPT SVF stages
    float fLp[2][2] = {};
    float fBp[2][2] = {};

    float readChorus(int ch, float delaySamples) const
    {
        float pos = float(fChorusWrite) - delaySamples;
        while (pos < 0.f) pos += float(kChorusMask + 1);
        const int i0 = int(pos) & kChorusMask;
        const int i1 = (i0 + 1) & kChorusMask;
        const float frac = pos - std::floor(pos);
        return fChorusBuf[ch][i0] + (fChorusBuf[ch][i1] - fChorusBuf[ch][i0]) * frac;
    }
};

} // namespace maquina::aether
