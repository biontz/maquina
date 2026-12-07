// AetherTables.hpp - deterministic band-limited mipmapped wavetables and harmonic
// cluster interval tables for Maquina Aether. Zero third-party dependencies.
//
// Layout:
//   - Analog continuum: 8 frames (Pulse 20% -> Pulse 50% -> Saw -> Saw/Tri -> Tri -> Sine)
//   - 2D Wavetable grid: 8 (Y/SCAN) x 8 (X/MORPH) frames covering:
//       row 0: pure/warm harmonic series
//       row 1: odd/hollow clarinets & squares
//       row 2: vowel/formant resonances (A-E-I-O-U sweeps)
//       row 3: organ / additive drawbar harmonics
//       row 4: glassy FM-like sidebands
//       row 5: metallic inharmonic-accented spectra
//       row 6: gritty folded / sync-like harmonic clusters
//       row 7: dark sub-heavy drone beds
//   Each frame has 8 mip levels (harmonics capped at 128, 64, 32, 16, 8, 4, 2, 1)
//   of 256 samples (+ 1 guard sample for branchless linear interpolation).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "AetherUnits.hpp"

namespace maquina::aether {

class AetherTables {
public:
    static constexpr int kTableSize = 256;
    static constexpr int kMips = 8;
    static constexpr int kAnalogFrames = 8;
    static constexpr int kGridX = 8;
    static constexpr int kGridY = 8;

    static const AetherTables& instance()
    {
        static const AetherTables tbl;
        return tbl;
    }

    // Lookup from analog continuum (morph in [0, 1], phase in [0, 1), inc = freq / kRate)
    float sampleAnalog(float phase, float inc, float morph) const
    {
        const float m = std::clamp(morph, 0.f, 1.f) * float(kAnalogFrames - 1);
        const int f0 = std::min(int(m), kAnalogFrames - 2);
        const float fm = m - float(f0);
        const int mip = mipForInc(inc);
        const float a = readMip(fAnalog[f0][mip], phase);
        const float b = readMip(fAnalog[f0 + 1][mip], phase);
        return a + (b - a) * fm;
    }

    // Lookup from 8x8 2D wavetable grid (x = morph [0,1], y = scan [0,1])
    float sampleGrid(float phase, float inc, float x, float y) const
    {
        const float fx = std::clamp(x, 0.f, 1.f) * float(kGridX - 1);
        const float fy = std::clamp(y, 0.f, 1.f) * float(kGridY - 1);
        const int x0 = std::min(int(fx), kGridX - 2);
        const int y0 = std::min(int(fy), kGridY - 2);
        const float tx = fx - float(x0);
        const float ty = fy - float(y0);
        const int mip = mipForInc(inc);
        const float v00 = readMip(fGrid[y0][x0][mip], phase);
        const float v10 = readMip(fGrid[y0][x0 + 1][mip], phase);
        const float v01 = readMip(fGrid[y0 + 1][x0][mip], phase);
        const float v11 = readMip(fGrid[y0 + 1][x0 + 1][mip], phase);
        const float v0 = v00 + (v10 - v00) * tx;
        const float v1 = v01 + (v11 - v01) * tx;
        return v0 + (v1 - v0) * ty;
    }

    // Diatonic/chord semitone offsets for 4-oscillator cluster scanning (Algo 3)
    // span in [-1, 1] interpolates/selects rich musical voicings around root
    static void diatonicOffsets(float span, float outSemi[4])
    {
        // 9 musical voicings from dark sub-fifth to wide shimmering ninths/octaves
        static constexpr float kChords[9][4] = {
            { -12.f,  -5.f,   0.f,   7.f }, // -1.0: deep sub fifths
            { -12.f,   0.f,   3.f,   7.f }, // -0.75: minor sub
            {  -5.f,   0.f,   2.f,   7.f }, // -0.50: sus2 / quartal
            {  -0.12f, 0.f,  +0.07f, +0.15f }, // -0.25: tight dark unison
            {   0.f,   0.f,   0.f,   0.f }, //  0.00: pure unison
            {   0.f,   7.f,  12.f,  19.f }, // +0.25: open fifths / power
            {   0.f,   3.f,   7.f,  10.f }, // +0.50: minor 7th
            {   0.f,   4.f,   7.f,  11.f }, // +0.75: major 7th
            {   0.f,   7.f,  12.f,  14.f }, // +1.00: luminous add9 / fifth
        };
        const float pos = (std::clamp(span, -1.f, 1.f) + 1.f) * 4.f; // 0..8
        const int idx = std::clamp(int(std::lround(pos)), 0, 8);
        for (int i = 0; i < 4; ++i) outSemi[i] = kChords[idx][i];
    }

private:
    float fAnalog[kAnalogFrames][kMips][kTableSize + 1] = {};
    float fGrid[kGridY][kGridX][kMips][kTableSize + 1] = {};

    static int mipForInc(float inc)
    {
        const float absInc = std::fabs(inc);
        // Max harmonic allowed below ~0.42 Nyquist: maxH = 0.42 / inc
        if (absInc <= 0.42f / 128.f) return 0;
        if (absInc <= 0.42f / 64.f)  return 1;
        if (absInc <= 0.42f / 32.f)  return 2;
        if (absInc <= 0.42f / 16.f)  return 3;
        if (absInc <= 0.42f / 8.f)   return 4;
        if (absInc <= 0.42f / 4.f)   return 5;
        if (absInc <= 0.42f / 2.f)   return 6;
        return 7;
    }

    static float readMip(const float* tbl, float phase)
    {
        float p = phase - std::floor(phase);
        const float idxF = p * float(kTableSize);
        const int i0 = int(idxF) & (kTableSize - 1);
        const float frac = idxF - float(int(idxF));
        return tbl[i0] + (tbl[i0 + 1] - tbl[i0]) * frac;
    }

    static void synthMips(const float harm[129], float out[kMips][kTableSize + 1])
    {
        static constexpr int kMaxH[kMips] = { 128, 64, 32, 16, 8, 4, 2, 1 };
        // Compute peak of highest-bandwidth mip for consistent normalization across mips
        float peak0 = 0.f;
        for (int m = 0; m < kMips; ++m) {
            const int maxH = kMaxH[m];
            for (int i = 0; i < kTableSize; ++i) {
                const float ph = kTwoPi * float(i) / float(kTableSize);
                float sum = 0.f;
                for (int h = 1; h <= maxH; ++h) {
                    const float a = harm[h];
                    if (a == 0.f) continue;
                    // Gentle Lanczos sigma rolloff near mip cutoff to suppress Gibbs ringing
                    const float x = float(h) / float(maxH + 1);
                    const float sigma = (maxH <= 2) ? 1.f : (std::sin(kPi * x) / (kPi * x));
                    sum += a * sigma * std::sin(ph * float(h));
                }
                out[m][i] = sum;
                if (m == 0) peak0 = std::max(peak0, std::fabs(sum));
            }
            const float norm = peak0 > 1e-5f ? (0.95f / peak0) : 1.f;
            for (int i = 0; i < kTableSize; ++i) out[m][i] *= norm;
            out[m][kTableSize] = out[m][0];
        }
    }

    AetherTables()
    {
        float h[129];

        // 1. Analog continuum (8 frames: narrow pulse -> square -> saw -> bright saw -> tri-saw -> tri -> warm -> sine)
        for (int f = 0; f < kAnalogFrames; ++f) {
            std::fill(h, h + 129, 0.f);
            for (int k = 1; k <= 128; ++k) {
                const float kf = float(k);
                const float saw = 1.f / kf;
                const float sqr = (k & 1) ? (1.f / kf) : 0.f;
                const float pulse20 = std::sin(kPi * 0.2f * kf) / kf;
                const float tri = (k & 1) ? (((k & 2) ? -1.f : 1.f) / (kf * kf)) : 0.f;
                const float sine = (k == 1) ? 1.f : 0.f;
                switch (f) {
                case 0: h[k] = pulse20; break;
                case 1: h[k] = 0.5f * pulse20 + 0.5f * sqr; break;
                case 2: h[k] = sqr; break;
                case 3: h[k] = 0.45f * sqr + 0.55f * saw; break;
                case 4: h[k] = saw; break;
                case 5: h[k] = 0.45f * saw + 0.55f * tri; break;
                case 6: h[k] = tri; break;
                default: h[k] = sine; break;
                }
            }
            synthMips(h, fAnalog[f]);
        }

        // 2. 8x8 2D wavetable grid
        for (int y = 0; y < kGridY; ++y) {
            for (int x = 0; x < kGridX; ++x) {
                std::fill(h, h + 129, 0.f);
                const float xf = float(x) / float(kGridX - 1); // 0..1 brightness/morph
                for (int k = 1; k <= 128; ++k) {
                    const float kf = float(k);
                    float a = 0.f;
                    switch (y) {
                    case 0: { // Warm harmonic continuum (sine -> rich saw)
                        const float slope = 2.6f - 1.7f * xf;
                        a = std::pow(kf, -slope);
                        break;
                    }
                    case 1: { // Hollow odd-harmonic reeds / clarinets
                        if (k & 1) a = std::pow(kf, -(2.1f - 1.15f * xf));
                        else a = 0.18f * xf * std::pow(kf, -1.6f);
                        break;
                    }
                    case 2: { // Vocal formant sweeps (two moving spectral peaks)
                        const float f1 = 2.5f + 5.5f * xf;
                        const float f2 = 14.f - 7.5f * xf;
                        const float g1 = std::exp(-0.35f * (kf - f1) * (kf - f1));
                        const float g2 = std::exp(-0.08f * (kf - f2) * (kf - f2));
                        a = (0.65f / kf) * (0.15f + 1.1f * g1 + 0.85f * g2);
                        break;
                    }
                    case 3: { // Additive organ / drawbar spectra
                        const bool draw = (k == 1 || k == 2 || k == 3 || k == 4 || k == 6 || k == 8 || k == 12 || k == 16);
                        if (draw) a = (1.f / std::sqrt(kf)) * (0.35f + 0.65f * std::sin(kf * (0.4f + 1.2f * xf)));
                        else if (k <= 24) a = 0.08f * xf / kf;
                        break;
                    }
                    case 4: { // Glassy FM-like sidebands
                        const float center = 3.f + 12.f * xf;
                        const float env = std::exp(-0.045f * (kf - center) * (kf - center));
                        a = (k == 1 ? 0.8f : 0.f) + 0.9f * env * std::cos(kf * 0.7f) / std::sqrt(kf);
                        break;
                    }
                    case 5: { // Metallic / bell-like clustered partials
                        const bool hit = (k == 1 || k == 3 || k == 5 || k == 7 || k == 11 || k == 13 || k == 17 ||
                                          k == 19 || k == 23 || k == 29 || k == 31 || k == 37);
                        if (hit) a = std::pow(kf, -(1.2f - 0.55f * xf)) * ((k % 3 == 0) ? -1.f : 1.f);
                        break;
                    }
                    case 6: { // Folded / sync-like resonant ripples
                        const float syncRatio = 2.5f + 9.0f * xf;
                        const float d = kf - syncRatio;
                        const float sinc = std::fabs(d) < 1e-3f ? 1.f : std::sin(kPi * d * 0.45f) / (kPi * d * 0.45f);
                        a = (0.35f / kf) + 0.85f * sinc / std::pow(kf, 0.45f);
                        break;
                    }
                    default: { // Dark sub-heavy drone textures
                        const float fPeak = 1.5f + 3.5f * xf;
                        a = std::exp(-0.22f * (kf - fPeak) * (kf - fPeak)) +
                            0.25f * xf * std::sin(kf * 1.1f) * std::pow(kf, -1.5f);
                        break;
                    }
                    }
                    h[k] = a;
                }
                synthMips(h, fGrid[y][x]);
            }
        }
    }
};

} // namespace maquina::aether
