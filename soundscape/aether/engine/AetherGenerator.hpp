// AetherGenerator.hpp - 24-algorithm stereo soundscape/texture oscillator bank.
//
// Bank 1 "ORIGIN":
//   0: Dual Analog      - 2 analog oscs (MORPH carrier, SCAN mod), WARP exp X-mod / ring mod
//   1: Wavefold Pair    - 2-osc dynamic wavefolder, WARP mod/carrier fb, FUSE CCW audio-rate mod tap
//   2: WT Phase Mod     - 4-osc 2D wavetable bank, WARP inter-osc PM / exp FM
//   3: Diatonic Cluster - 4-osc cluster scanner quantized to diatonic/chord intervals (SPAN + stereo)
//   4: Free Cluster     - 4-osc unquantized microtonal cluster scanner for beating drones & pads
//   5: VOSIM Formant    - stereo dual-formant damped sin^2 pulse train (MORPH formant, SCAN pulses/decay)
//   6: Vector Pad       - 4-corner stereo vector synth with optional Lissajous orbit (MORPH X, SCAN Y)
//   7: Additive         - 16-partial stereo additive bank with stretch/inharmonicity & spectral comb
//
// Bank 2 "ABYSS":
//   8: Supersaw Swarm   - 7-osc band-limited stereo hypersaw + sub/fifth weight & industrial fold
//   9: Bowed String     - stereo dual friction-bowed waveguides with contact position & overblow
//  10: Modal Resonator  - 6-mode stereo resonant wood/bell/plate/gong bank with stochastic mallets
//  11: Through-Zero FM  - 2-pair stereo true through-zero linear FM with self & cross-pair feedback
//  12: Phase Distortion - dual stereo phase distortion & windowed resonant peaks + ring mod
//  13: Pulsar Cloud     - stereo Curtis Roads pulsar/grain train with formant scatter & FM
//  14: Chaos Attractor  - pitch-tracked dual Rössler chaotic oscillator (limit cycle -> industrial roar)
//  15: Aero Noise       - stereo dual-band tuned wind/crackle/shortwave resonant noise generator
//
// Bank 3 "XENOS":
//  16: Scanned Synth    - 64-mass sub-audio spring-damper ring scanned at audio rate (Verplank/Mathews)
//  17: Stochastic Walk  - dynamic stochastic per-cycle random-walk breakpoint synthesis
//  18: Wave Terrain     - 2D stereo Lissajous orbit tracing 3D topographical surfaces z = f(x, y)
//  19: Feedback Loop    - dual cross-coupled self-modulating nonlinear feedback delay network
//  20: Shift-Reg Chaos  - dual-VCO + stereo 8-bit XOR shift register (Free/Clock) + PWM + SVF
//  21: Dual Drone       - dual VCOs + sine PWM + Saw/Slide LFO + dual cascaded VCF
//  22: Organismic       - 4-voice paired hyper-FM + analog power-rail pitch sag
//  23: Bytebeat CMOS    - 4040/XOR + pitch-tracked Bytebeat fractal logic synthesizer
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "AetherTables.hpp"
#include "AetherUnits.hpp"

namespace maquina::aether {

class AetherGenerator {
public:
    static constexpr int kStrMax = 4096;
    static constexpr int kStrMask = kStrMax - 1;

    AetherGenerator() : fStrBuf(2 * kStrMax, 0.f) {}

    void reset(uint32_t seed)
    {
        fRng = seed ? (seed * 747796405u + 2891336453u) : 0x9E3779B9u;
        for (int i = 0; i < 4; ++i) {
            fPh[i] = float((seed * 2654435761u + uint32_t(i) * 40503u) & 0xFFFFu) / 65536.f;
            fPrev[i] = 0.f;
            fSemiSm[i] = 0.f;
        }
        for (int i = 0; i < 7; ++i)
            fSwarmPh[i] = float((seed * 2246822519u + uint32_t(i) * 3266489917u) & 0xFFFFu) / 65536.f;
        fCurAlgo = -1;
        fFade = 1.f;
        fOrbitPh = 0.f;
        fAddTick = 0;
        for (int i = 0; i < 16; ++i) {
            fAddPh[i] = float((seed * 1664525u + uint32_t(i) * 22695477u) & 0xFFFFu) / 65536.f;
            fAddInc[i] = 0.f;
            fAddAmpL[i] = fAddAmpR[i] = 0.f;
        }
        std::fill(fStrBuf.begin(), fStrBuf.end(), 0.f);
        for (int c = 0; c < 2; ++c) {
            fStrWrite[c] = 0;
            fStrLp[c] = 0.f;
            fStrDcX[c] = fStrDcY[c] = 0.f;
            fStrDelaySm[c] = 360.f;
            fGrainJit[c] = 0.f;
            fGrainAmp[c] = 1.f;
            fChaosDcX[c] = fChaosDcY[c] = 0.f;
        }
        fStrSemiSm = 0.f;
        fModTick = 0;
        for (int c = 0; c < 2; ++c) {
            for (int m = 0; m < 6; ++m) {
                fModS1[c][m] = fModS2[c][m] = 0.f;
                fModA1[c][m] = fModA2[c][m] = fModA3[c][m] = 0.f;
                fModG[c][m] = 0.1f;
                fModK[c][m] = 0.1f;
                fModAmp[c][m] = 0.f;
            }
        }
        fAeroTick = 0;
        for (int i = 0; i < 4; ++i) {
            fAeroS1[i] = fAeroS2[i] = 0.f;
            fAeroA1[i] = fAeroA2[i] = fAeroA3[i] = 0.f;
            fAeroG[i] = 0.1f;
            fAeroK[i] = 0.5f;
        }
        fCx[0] = 0.6f; fCy[0] = 0.1f; fCz[0] = 0.05f;
        fCx[1] = -0.5f; fCy[1] = 0.25f; fCz[1] = 0.08f;
        fPink[0] = fPink[1] = fPink[2] = 0.f;
        fBrown = 0.f;
        fGust = 0.f;
        resetScanned();
        resetStochWalk();
        resetBank3Hw(seed);
        fFbLast[0] = fFbLast[1] = 0.f;
    }

    // Generate one stereo sample + audio-rate modulation tap for Processor (Algo 1 FUSE CCW)
    // baseHz: smoothed oscillator root frequency (Hz)
    // morph, scan: [0, 1]; warp, span, fuse: [-1, 1]
    void renderSample(int algo, float baseHz, float morph, float scan, float warp, float span, float fuse,
                      bool genClocked, float tempoBpm,
                      float& outL, float& outR, float& audioModTap)
    {
        const int a = std::clamp(algo, 0, kNumAlgos - 1);
        if (fCurAlgo < 0) fCurAlgo = a;
        if (a != fCurAlgo) {
            fCurAlgo = a;
            fFade = 0.f; // 15 ms anti-click ramp on algorithm switch
            fAddTick = 0;
            fModTick = 0;
            fAeroTick = 0;
            if (a == 9 || a == 19) {
                std::fill(fStrBuf.begin(), fStrBuf.end(), 0.f);
                fStrLp[0] = fStrLp[1] = 0.f;
                fStrDcX[0] = fStrDcX[1] = fStrDcY[0] = fStrDcY[1] = 0.f;
                fFbLast[0] = fFbLast[1] = 0.f;
            } else if (a == 10) {
                for (int c = 0; c < 2; ++c)
                    for (int m = 0; m < 6; ++m) fModS1[c][m] = fModS2[c][m] = 0.f;
            } else if (a == 14) {
                fCx[0] = 0.6f; fCy[0] = 0.1f; fCz[0] = 0.05f;
                fCx[1] = -0.5f; fCy[1] = 0.25f; fCz[1] = 0.08f;
                fChaosDcX[0] = fChaosDcX[1] = fChaosDcY[0] = fChaosDcY[1] = 0.f;
            } else if (a == 15) {
                for (int i = 0; i < 4; ++i) fAeroS1[i] = fAeroS2[i] = 0.f;
            } else if (a == 16) {
                resetScanned();
            } else if (a == 17) {
                resetStochWalk();
            } else if (a == 18) {
                fChaosDcX[0] = fChaosDcX[1] = fChaosDcY[0] = fChaosDcY[1] = 0.f;
            } else if (a >= 20) {
                resetBank3Hw(fRng);
            }
        }
        if (fFade < 1.f) fFade = std::min(1.f, fFade + 1.f / (0.015f * kRateF));

        const AetherTables& tbl = AetherTables::instance();
        const float hz = std::clamp(baseHz, 16.f, 12000.f);
        audioModTap = 0.f;
        float l = 0.f, r = 0.f;

        switch (a) {
        case 0: { // Dual Analog: carrier (MORPH) + modulator (SCAN), WARP CCW exp X-mod / CW ring mod
            const float semi = span * 24.f; // ±2 octaves modulator offset
            const float modHz = std::clamp(hz * std::pow(2.f, semi / 12.f), 8.f, 16000.f);
            const float modInc = modHz / kRateF;
            const float mod = tbl.sampleAnalog(fPh[1], modInc, scan);

            const float xmodAmt = std::clamp(-warp, 0.f, 1.f);
            const float ringAmt = std::clamp(warp, 0.f, 1.f);

            // Exponential cross-modulation on carrier pitch (bounded for stability)
            const float carHz = std::clamp(hz * std::pow(2.f, xmodAmt * 2.2f * mod), 12.f, 18000.f);
            const float carInc = carHz / kRateF;
            const float car = tbl.sampleAnalog(fPh[0], carInc, morph);

            // Subtle stereo detuned twin for wide stereo presence
            const float carIncR = std::clamp(carHz * (1.f + 0.0025f * (0.4f + std::fabs(span))), 12.f, 18000.f) / kRateF;
            const float carR = tbl.sampleAnalog(fPh[2], carIncR, morph);

            const float ringL = car * mod;
            const float ringR = carR * mod;
            l = car * (1.f - 0.55f * ringAmt) + ringL * (0.85f * ringAmt) + 0.22f * mod;
            r = carR * (1.f - 0.55f * ringAmt) + ringR * (0.85f * ringAmt) + 0.22f * mod;

            advance(0, carInc);
            advance(1, modInc);
            advance(2, carIncR);
            break;
        }

        case 1: { // Wavefold Pair: dynamic harmonic folding, WARP CCW mod fb / CW carrier fb
            const float ratio = std::pow(2.f, span * 1.5f); // 0.35x .. 2.83x
            const float modFb = std::clamp(-warp, 0.f, 1.f);
            const float carFb = std::clamp(warp, 0.f, 1.f);
            const float modInc = std::clamp(hz * ratio, 12.f, 16000.f) / kRateF;
            const float carInc = hz / kRateF;

            const float mod = std::sin(kTwoPi * (fPh[1] + 0.35f * modFb * fPrev[1]));
            const float car = tbl.sampleGrid(fPh[0] + 0.32f * carFb * fPrev[0], carInc, morph, scan * 0.5f);
            fPrev[0] = car;
            fPrev[1] = mod;

            // Multi-stage sinusoidal wavefolder driven by MORPH + WARP intensity + SCAN symmetry
            const float foldGain = 1.f + (2.5f * morph + 3.2f * std::fabs(warp)) * (0.65f + 0.35f * std::fabs(mod));
            const float asym = (scan - 0.5f) * 0.9f;
            const float fL = std::sin(foldGain * (car + 0.45f * mod) + asym);
            const float fR = std::sin(foldGain * (car - 0.45f * mod) - asym * 0.7f);
            l = 0.78f * fL + 0.22f * softClip(car * 1.5f);
            r = 0.78f * fR + 0.22f * softClip(mod * 1.5f);

            // FUSE CCW routes oscillator energy to audio-rate modulate Processor delay lines
            if (fuse < -0.01f) audioModTap = (-fuse) * 0.5f * (fL + fR);

            advance(0, carInc);
            advance(1, modInc);
            break;
        }

        case 2: { // 4-Osc Wavetable Phase Mod (2D MORPH/SCAN, WARP CCW PM / CW exp FM)
            const float pmAmt = std::clamp(-warp, 0.f, 1.f);
            const float fmAmt = std::clamp(warp, 0.f, 1.f);
            // Stereo detuned 4-osc spread from SPAN
            static constexpr float kSpreadMult[4] = { -1.0f, -0.33f, +0.37f, +1.05f };
            static constexpr float kPanL[4] = { 0.88f, 0.62f, 0.38f, 0.12f };
            static constexpr float kPanR[4] = { 0.12f, 0.38f, 0.62f, 0.88f };

            float sumL = 0.f, sumR = 0.f;
            for (int i = 0; i < 4; ++i) {
                const float detSemi = kSpreadMult[i] * (0.08f + 1.8f * std::fabs(span)) * (span < 0.f ? 0.5f : 1.f);
                const float octShift = (span < -0.5f && i == 0) ? -12.f : (span > 0.65f && i == 3 ? 12.f : 0.f);
                const float fmPrev = fPrev[(i + 3) & 3];
                const float oHz = std::clamp(hz * std::pow(2.f, (detSemi + octShift) / 12.f) *
                                             std::pow(2.f, fmAmt * 1.6f * fmPrev), 12.f, 18000.f);
                const float inc = oHz / kRateF;
                const float phOffset = pmAmt * 0.32f * fmPrev;
                // Slightly offset each oscillator's X/Y position for rich stereo cluster width
                const float xi = std::clamp(morph + (float(i) - 1.5f) * 0.08f, 0.f, 1.f);
                const float yi = std::clamp(scan + (float(i) - 1.5f) * 0.06f, 0.f, 1.f);
                const float s = tbl.sampleGrid(fPh[i] + phOffset, inc, xi, yi);
                fPrev[i] = s;
                sumL += s * kPanL[i];
                sumR += s * kPanR[i];
                advance(i, inc);
            }
            l = sumL * 0.45f;
            r = sumR * 0.45f;
            break;
        }

        case 3: { // 4-Osc Diatonic Cluster Scanning (quantized chords, SPAN CW adds stereo width)
            float targetSemi[4];
            AetherTables::diatonicOffsets(span, targetSemi);
            const float fbAmt = std::clamp(-warp, 0.f, 1.f);
            const float fmAmt = std::clamp(warp, 0.f, 1.f);
            const float width = 0.25f + 0.75f * std::clamp(span > 0.f ? span : -0.35f * span, 0.f, 1.f);

            float sumL = 0.f, sumR = 0.f;
            for (int i = 0; i < 4; ++i) {
                // Smooth chord transitions (18 ms) so sweeping SPAN feels glassy, not stepped-clicky
                fSemiSm[i] += (targetSemi[i] - fSemiSm[i]) * (1.f / (0.018f * kRateF));
                // Subtle natural beating so unison isn't phase-cancelled
                const float beat = (float(i) - 1.5f) * 0.035f;
                const float prevNeighbor = fPrev[(i + 1) & 3];
                const float oHz = std::clamp(hz * std::pow(2.f, (fSemiSm[i] + beat) / 12.f) *
                                             std::pow(2.f, fmAmt * 1.4f * prevNeighbor), 14.f, 18000.f);
                const float inc = oHz / kRateF;
                // Cluster scanning: MORPH + SCAN stagger each voice across the 2D wavetable space
                const float xi = std::clamp(morph + float(i) * 0.11f * (0.5f + scan) - 0.16f, 0.f, 1.f);
                const float yi = std::clamp(scan + float(i) * 0.09f - 0.13f, 0.f, 1.f);
                const float s = tbl.sampleGrid(fPh[i] + 0.28f * fbAmt * fPrev[i], inc, xi, yi);
                fPrev[i] = s;
                const float pan = 0.5f + ((float(i) - 1.5f) / 1.5f) * 0.45f * width;
                sumL += s * (1.f - pan);
                sumR += s * pan;
                advance(i, inc);
            }
            l = sumL * 0.48f;
            r = sumR * 0.48f;
            break;
        }

        case 4: { // Algo 4: 4-Osc Unquantized Free Cluster Scanning (microtonal beating & dense drones)
            const float fbAmt = std::clamp(-warp, 0.f, 1.f);
            const float fmAmt = std::clamp(warp, 0.f, 1.f);
            // Non-uniform irrational-ish spread ratios for organic non-repeating beating
            static constexpr float kFreeRatios[4] = { -1.0f, -0.371f, +0.419f, +1.137f };
            // Continuous spread: small detune near 0, wide microtonal/harmonic swarm toward ±1
            const float spreadSemi = span * (0.6f + 11.4f * std::fabs(span));
            const float width = 0.35f + 0.65f * std::fabs(span);

            float sumL = 0.f, sumR = 0.f;
            for (int i = 0; i < 4; ++i) {
                const float semi = kFreeRatios[i] * spreadSemi;
                const float prevNeighbor = fPrev[(i + 3) & 3];
                const float oHz = std::clamp(hz * std::pow(2.f, semi / 12.f) *
                                             std::pow(2.f, fmAmt * 1.5f * prevNeighbor), 14.f, 18000.f);
                const float inc = oHz / kRateF;
                const float xi = std::clamp(morph + kFreeRatios[i] * 0.14f, 0.f, 1.f);
                const float yi = std::clamp(scan + kFreeRatios[3 - i] * 0.12f, 0.f, 1.f);
                const float s = tbl.sampleGrid(fPh[i] + 0.30f * fbAmt * fPrev[i], inc, xi, yi);
                fPrev[i] = s;
                const float pan = 0.5f + ((float(i) - 1.5f) / 1.5f) * 0.48f * width;
                sumL += s * (1.f - pan);
                sumR += s * pan;
                advance(i, inc);
            }
            l = sumL * 0.48f;
            r = sumR * 0.48f;
            break;
        }

        case 5: { // Algo 5: VOSIM Formant (stereo dual-formant damped sin^2 pulse train)
            // Fundamental phase fPh[0] (L) and subtly spread fPh[1] (R)
            // MORPH: formant frequency ratio (1.5x .. 14x fundamental, band-limited below 0.42 Nyquist)
            // SCAN: number of sin^2 pulses N (1.2 .. 7.5) & decay steepness
            // SPAN: stereo formant split (F2 offset) + detune/sub-formant CCW
            // WARP: CCW = formant throat flutter/breath FM, CW = cross-formant metallic FM
            const float flutterAmt = std::clamp(-warp, 0.f, 1.f);
            const float fmAmt = std::clamp(warp, 0.f, 1.f);

            // Slow/audio throat mod oscillator on fPh[2]
            const float modHz = std::clamp(hz * (flutterAmt > 0.f ? 0.503f : 1.5f), 8.f, 8000.f);
            const float modOsc = std::sin(kTwoPi * fPh[2]);
            advance(2, modHz / kRateF);

            const float baseFormRatio = 1.5f * std::pow(9.5f, morph); // 1.5 .. 14.25
            const float ratioL = std::clamp(baseFormRatio * std::pow(2.f, span * 0.45f) *
                                            (1.f + 0.35f * fmAmt * modOsc), 1.0f, 16.f);
            const float ratioR = std::clamp(baseFormRatio * std::pow(2.f, -span * 0.55f + 0.12f) *
                                            (1.f - 0.35f * fmAmt * modOsc), 1.0f, 16.f);
            // Cap formant frequency safely below Nyquist to keep VOSIM smooth at high pitches
            const float maxR = std::max(1.f, (0.38f * kRateF) / hz);
            const float rL = std::min(ratioL, maxR);
            const float rR = std::min(ratioR, maxR);

            // Pulse count N (1.5 .. 7.5) and per-pulse geometric decay b (0.45 .. 0.88)
            const float nPulses = 1.5f + 6.0f * scan;
            const float decayB = 0.88f - 0.40f * (1.f - scan);

            auto evalVosim = [&](float ph, float ratio) -> float {
                // Position in formant half-cycles within one fundamental period [0, ratio)
                const float u = ph * ratio;
                if (u >= nPulses) return 0.f;
                const int pulseIdx = int(u);
                const float frac = u - float(pulseIdx);
                const float s = std::sin(kPi * frac);
                // Smooth fade on the fractional last pulse so sweeping SCAN is click-free
                float tailEnv = 1.f;
                if (float(pulseIdx + 1) > nPulses) tailEnv = std::clamp(nPulses - float(pulseIdx), 0.f, 1.f);
                const float amp = std::pow(decayB, float(pulseIdx)) * tailEnv;
                // Centred sin^2 pulse (removes DC bias naturally)
                return (s * s - 0.35f * tailEnv * amp) * amp;
            };

            const float detR = (span < 0.f) ? std::pow(2.f, span * 0.25f) : (1.f + 0.004f * (0.3f + span));
            const float incL = std::clamp(hz * (1.f + 0.04f * flutterAmt * modOsc), 12.f, 14000.f) / kRateF;
            const float incR = std::clamp(hz * detR * (1.f - 0.04f * flutterAmt * modOsc), 12.f, 14000.f) / kRateF;

            const float vL = evalVosim(fPh[0], rL);
            const float vR = evalVosim(fPh[1], rR);
            // Gentle vocal sub-fundamental warmth blended when SPAN CCW
            const float sub = std::sin(kTwoPi * fPh[0]) * (0.22f + 0.28f * std::clamp(-span, 0.f, 1.f));
            l = softClip((vL * 1.35f + sub) * 0.85f);
            r = softClip((vR * 1.35f + sub) * 0.85f);

            advance(0, incL);
            advance(1, incR);
            break;
        }

        case 6: { // Algo 6: Vector Pad (4-corner stereo vector synthesis)
            // 4 corners: A (West/Warm Analog), B (East/Glassy FM), C (South/Formant), D (North/Organ-Metallic)
            // MORPH = X (0..1), SCAN = Y (0..1)
            // WARP CCW = autonomous Lissajous vector orbit around (MORPH, SCAN); WARP CW = corner wavefold/skew
            // SPAN: 0 = unison, CW = harmonic corner intervals (-12, 0, +7, +12 st), CCW = lush detuned spread
            const float orbitAmt = std::clamp(-warp, 0.f, 1.f);
            const float foldAmt = std::clamp(warp, 0.f, 1.f);

            fOrbitPh += (0.08f + 1.45f * orbitAmt * orbitAmt) / kRateF;
            if (fOrbitPh >= 1.f) fOrbitPh -= 1.f;
            const float ox = 0.42f * orbitAmt * std::sin(kTwoPi * fOrbitPh);
            const float oy = 0.42f * orbitAmt * std::sin(kTwoPi * fOrbitPh * 1.5f + 0.8f);
            const float vx = std::clamp(morph + ox, 0.f, 1.f);
            const float vy = std::clamp(scan + oy, 0.f, 1.f);

            // Bilinear corner weights (sum to 1.0)
            const float w0 = (1.f - vx) * (1.f - vy); // SW: warm analog/drone
            const float w1 = vx * (1.f - vy);         // SE: glassy FM/bell
            const float w2 = (1.f - vx) * vy;         // NW: vowel formant/reed
            const float w3 = vx * vy;                 // NE: bright organ/metallic
            const float weights[4] = { w0, w1, w2, w3 };

            static constexpr float kHarmSemi[4] = { -12.f, 0.f, 7.f, 12.f };
            static constexpr float kDetSemi[4]  = { -0.28f, -0.09f, +0.11f, +0.31f };
            static constexpr float kCornerX[4]  = { 0.25f, 0.72f, 0.45f, 0.85f };
            static constexpr float kCornerY[4]  = { 0.05f, 0.58f, 0.30f, 0.75f };
            static constexpr float kPanL[4]     = { 0.82f, 0.22f, 0.72f, 0.30f };
            static constexpr float kPanR[4]     = { 0.18f, 0.78f, 0.28f, 0.70f };

            float sumL = 0.f, sumR = 0.f;
            for (int i = 0; i < 4; ++i) {
                float semi = 0.f;
                if (span >= 0.f) {
                    // CW: smoothly blend into harmonic intervals as SPAN rises
                    semi = kHarmSemi[i] * std::min(span * 1.25f, 1.f) + kDetSemi[i] * 0.25f;
                } else {
                    // CCW: rich microtonal/chorus detune spread
                    semi = kDetSemi[i] * (1.f + 4.5f * (-span));
                }
                const float oHz = std::clamp(hz * std::pow(2.f, semi / 12.f), 14.f, 18000.f);
                const float inc = oHz / kRateF;
                float s = tbl.sampleGrid(fPh[i], inc, kCornerX[i], kCornerY[i]);
                if (foldAmt > 0.005f) {
                    const float fg = 1.f + 3.0f * foldAmt;
                    s = s * (1.f - 0.6f * foldAmt) + std::sin(s * fg) * (0.75f * foldAmt);
                }
                const float ws = s * weights[i];
                sumL += ws * (0.5f + (kPanL[i] - 0.5f) * (0.35f + 0.65f * std::fabs(span)));
                sumR += ws * (0.5f + (kPanR[i] - 0.5f) * (0.35f + 0.65f * std::fabs(span)));
                advance(i, inc);
            }
            l = sumL * 1.35f;
            r = sumR * 1.35f;
            break;
        }

        case 7: { // Algo 7: 16-Partial Stereo Additive Synthesis (stretch/inharmonicity + spectral comb)
            // MORPH: spectral tilt & resonant harmonic peak (1..16)
            // SCAN: harmonic mask (all -> odd hollow -> fifth/octave -> bell sparse)
            // SPAN: inharmonicity stretch! 0 = harmonic k*f0; CW = metallic bell stretch k^(1+s); CCW = compressed dark k^(1-s)
            // WARP: CCW = moving spectral comb/phaser across partials; CW = bright upper harmonic overdrive/FM
            const float combAmt = std::clamp(-warp, 0.f, 1.f);
            const float brightFold = std::clamp(warp, 0.f, 1.f);

            fOrbitPh += (0.18f + 2.2f * combAmt) / kRateF;
            if (fOrbitPh >= 1.f) fOrbitPh -= 1.f;

            // Update partial frequencies & stereo gains every 16 samples (0.33 ms): keeps Pi CPU tiny!
            if ((fAddTick++ & 15) == 0) {
                const float stretchExp = (span >= 0.f) ? (1.f + 0.32f * span) : (1.f + 0.22f * span);
                const float peakPartial = 1.f + 13.f * morph;
                const float tiltSlope = 1.9f - 1.35f * morph;
                const float nyquistLimit = 0.44f * kRateF;
                const float width = 0.25f + 0.55f * std::min(1.f, std::fabs(span) + 0.35f * combAmt);

                float rawAmp[16];
                float normW = 0.f;
                for (int k = 1; k <= 16; ++k) {
                    const float kf = float(k);
                    const float pHz = hz * std::pow(kf, stretchExp);
                    if (pHz >= nyquistLimit) {
                        fAddInc[k - 1] = 0.f;
                        rawAmp[k - 1] = 0.f;
                        continue;
                    }
                    fAddInc[k - 1] = pHz / kRateF;
                    float antiAlias = 1.f;
                    if (pHz > 0.36f * kRateF)
                        antiAlias = std::clamp((nyquistLimit - pHz) / (0.08f * kRateF), 0.f, 1.f);

                    const float dPeak = kf - peakPartial;
                    const float formant = std::exp(-0.14f * dPeak * dPeak);
                    float amp = (std::pow(kf, -tiltSlope) + 0.75f * morph * formant) * antiAlias;

                    float mask = 1.f;
                    if (scan <= 0.333f) {
                        const float t = scan * 3.f;
                        const float odd = (k & 1) ? 1.f : 0.12f;
                        mask = 1.f + (odd - 1.f) * t;
                    } else if (scan <= 0.666f) {
                        const float t = (scan - 0.333f) * 3.f;
                        const float odd = (k & 1) ? 1.f : 0.12f;
                        const float org = (k == 1 || k == 2 || k == 3 || k == 4 || k == 6 || k == 8 || k == 12 || k == 16) ? 1.f : 0.08f;
                        mask = odd + (org - odd) * t;
                    } else {
                        const float t = (scan - 0.666f) * 3.f;
                        const float org = (k == 1 || k == 2 || k == 3 || k == 4 || k == 6 || k == 8 || k == 12 || k == 16) ? 1.f : 0.08f;
                        const float bell = (k == 1 || k == 2 || k == 5 || k == 7 || k == 11 || k == 13) ? 1.15f : 0.05f;
                        mask = org + (bell - org) * t;
                    }
                    amp *= mask;

                    if (combAmt > 0.005f) {
                        const float wave = 0.5f + 0.5f * std::sin(kTwoPi * (fOrbitPh + kf * 0.16f));
                        amp *= (1.f - 0.85f * combAmt) + 0.85f * combAmt * wave;
                    }
                    rawAmp[k - 1] = amp;
                    normW += amp;
                }
                const float gain = 1.15f / (1.0f + 0.38f * normW);
                for (int k = 1; k <= 16; ++k) {
                    const float pan = (k == 1) ? 0.5f : ((k & 1) ? (0.5f - 0.45f * width) : (0.5f + 0.45f * width));
                    const float aG = rawAmp[k - 1] * gain;
                    fAddAmpL[k - 1] = aG * (1.f - pan);
                    fAddAmpR[k - 1] = aG * pan;
                }
            }

            float sumL = 0.f, sumR = 0.f;
            for (int i = 0; i < 16; ++i) {
                const float inc = fAddInc[i];
                if (inc <= 0.f) continue;
                fAddPh[i] += inc;
                if (fAddPh[i] >= 1.f) fAddPh[i] -= 1.f;
                const float s = fastSin01(fAddPh[i]);
                sumL += s * fAddAmpL[i];
                sumR += s * fAddAmpR[i];
            }
            l = sumL;
            r = sumR;
            if (brightFold > 0.005f) {
                const float fg = 1.f + 2.6f * brightFold;
                l = l * (1.f - 0.45f * brightFold) + std::sin(l * fg) * (0.55f * brightFold);
                r = r * (1.f - 0.45f * brightFold) + std::sin(r * fg) * (0.55f * brightFold);
            }
            break;
        }

        case 8: { // Algo 8 (2·1): Supersaw Swarm (7-osc band-limited hypersaw + sub/fifth + industrial fold)
            const float driftAmt = std::clamp(-warp, 0.f, 1.f);
            const float gritAmt = std::clamp(warp, 0.f, 1.f);
            fOrbitPh += (0.14f + 1.15f * driftAmt) / kRateF;
            if (fOrbitPh >= 1.f) fOrbitPh -= 1.f;

            // MORPH: warm tri-saw (0.75) -> classic saw (0.57) -> hollow square (0.28) -> razor pulse (0.0)
            const float waveM = std::clamp(0.75f * (1.f - morph), 0.f, 1.f);
            // JP-style asymmetric detune ratios
            static constexpr float kDet[7] = { -1.0f, -0.628f, -0.219f, 0.0f, +0.237f, +0.641f, +1.031f };
            static constexpr float kPanL[7] = { 0.92f, 0.22f, 0.72f, 0.50f, 0.28f, 0.78f, 0.08f };
            static constexpr float kPanR[7] = { 0.08f, 0.78f, 0.28f, 0.50f, 0.72f, 0.22f, 0.92f };

            const float spreadSemi = (span >= 0.f) ? (0.04f + 0.92f * span * (0.45f + 0.55f * span))
                                                   : (0.03f + 0.42f * (-span));
            const float width = (span >= 0.f) ? (0.35f + 0.65f * span) : (0.20f + 0.35f * (-span));
            const float sideGain = 0.28f + 0.72f * std::min(scan * 1.45f, 1.f);

            float sumL = 0.f, sumR = 0.f;
            for (int i = 0; i < 7; ++i) {
                const float drift = driftAmt * 0.14f * fastSin01(fOrbitPh + float(i) * 0.143f);
                const float semi = kDet[i] * spreadSemi + drift;
                // Accurate 2nd-order exp2 approximation for |semi| <= 1.2 st (< 0.02 cent error, zero pow()!)
                const float x = semi * 0.057762265f; // ln(2) / 12
                const float oHz = std::clamp(hz * (1.f + x + 0.5f * x * x), 14.f, 18000.f);
                const float inc = oHz / kRateF;
                const float s = tbl.sampleAnalog(fSwarmPh[i], inc, waveM);
                const float g = (i == 3) ? 1.0f : sideGain;
                const float pL = 0.5f + (kPanL[i] - 0.5f) * width;
                const float pR = 0.5f + (kPanR[i] - 0.5f) * width;
                sumL += s * g * pL;
                sumR += s * g * pR;
                fSwarmPh[i] += inc;
                if (fSwarmPh[i] >= 1.f) fSwarmPh[i] -= 1.f;
            }

            // Sub-octave (-12 st) when SPAN CCW or high SCAN; Power fifth (+7 st) when SCAN > 0.5
            const float subAmt = std::clamp(-span * 0.55f + std::max(0.f, scan - 0.45f) * 0.85f, 0.f, 0.75f);
            const float fifthAmt = std::clamp((scan - 0.52f) * 1.4f, 0.f, 0.65f);
            const float subInc = std::clamp(hz * 0.5f, 10.f, 10000.f) / kRateF;
            const float fifInc = std::clamp(hz * 1.498307f, 14.f, 18000.f) / kRateF;
            const float subS = tbl.sampleAnalog(fPh[0], subInc, 0.85f);
            const float fifS = tbl.sampleAnalog(fPh[1], fifInc, waveM);
            advance(0, subInc);
            advance(1, fifInc);

            const float norm = 1.f / (1.0f + 2.8f * sideGain);
            l = sumL * norm * 1.35f + subS * subAmt * 0.45f + fifS * fifthAmt * 0.35f;
            r = sumR * norm * 1.35f + subS * subAmt * 0.45f + fifS * fifthAmt * 0.35f;

            if (gritAmt > 0.005f) {
                const float fg = 1.f + 2.8f * gritAmt;
                l = l * (1.f - 0.5f * gritAmt) + std::sin(l * fg) * (0.62f * gritAmt);
                r = r * (1.f - 0.5f * gritAmt) + std::sin(r * fg) * (0.62f * gritAmt);
            }
            l = softClip(l * 0.95f);
            r = softClip(r * 0.95f);
            break;
        }

        case 9: { // Algo 9 (2·2): Bowed String (stereo friction-bowed physical waveguides)
            const float scrapeAmt = std::clamp(-warp, 0.f, 1.f);
            const float overblow = std::clamp(warp, 0.f, 1.f);

            // SPAN CCW: micro-detuned unison cello section; SPAN CW: sympathetic intervals (0, +5, +7, +12 st)
            float targetSemi = 0.f;
            if (span < 0.f) {
                targetSemi = span * 0.35f; // subtle rich beating
            } else {
                static constexpr float kSymp[5] = { 0.04f, 0.14f, 5.f, 7.f, 12.f };
                const int idx = std::clamp(int(std::lround(span * 4.f)), 0, 4);
                targetSemi = kSymp[idx];
            }
            fStrSemiSm += (targetSemi - fStrSemiSm) * (1.f / (0.025f * kRateF));

            const float hzL = std::clamp(hz, 18.f, 6000.f);
            const float hzR = std::clamp(hz * std::pow(2.f, fStrSemiSm / 12.f), 18.f, 6000.f);
            const float tgtDL = std::clamp(kRateF / hzL - 0.5f, 6.f, float(kStrMax - 12));
            const float tgtDR = std::clamp(kRateF / hzR - 0.5f, 6.f, float(kStrMax - 12));
            fStrDelaySm[0] += (tgtDL - fStrDelaySm[0]) * (1.f / (0.010f * kRateF));
            fStrDelaySm[1] += (tgtDR - fStrDelaySm[1]) * (1.f / (0.010f * kRateF));

            // Slow bow-arm breath + rosin noise
            fOrbitPh += (0.28f + 2.4f * scrapeAmt) / kRateF;
            if (fOrbitPh >= 1.f) fOrbitPh -= 1.f;
            const float bowBreath = 0.88f + 0.12f * fastSin01(fOrbitPh);

            // Subtle phase-locked bow seed keeps Helmholtz slip-stick locked & singing across all pitches
            const float seedL = fastSin01(fPh[0]);
            const float seedR = fastSin01(fPh[1]);
            const float overL = fastSin01(fPh[2]);
            const float overR = fastSin01(fPh[3]);
            advance(0, hzL / kRateF);
            advance(1, hzR / kRateF);
            advance(2, std::min(hzL * 2.f, 16000.f) / kRateF);
            advance(3, std::min(hzR * 2.f, 16000.f) / kRateF);

            const float vBow = (0.24f + 0.62f * morph) * bowBreath;
            const float lpAlpha = std::clamp(0.18f + 0.68f * morph + 0.10f * overblow, 0.14f, 0.92f);
            const float fbGain = 0.978f - 0.025f * (1.f - morph);
            // SCAN controls bow contact / pickup tap ratio along the string (0.08 sul ponticello .. 0.48 sul tasto)
            const float tapFrac = 0.08f + 0.40f * scan;

            float outS[2];
            for (int c = 0; c < 2; ++c) {
                const float dLen = fStrDelaySm[c];
                const float nut = readStr(c, dLen);
                const float pick = readStr(c, std::max(3.f, dLen * tapFrac));

                // 1-pole loop damping + DC blocker
                fStrLp[c] += (nut - fStrLp[c]) * lpAlpha;
                const float dc = fStrLp[c] - fStrDcX[c] + 0.996f * fStrDcY[c];
                fStrDcX[c] = fStrLp[c];
                fStrDcY[c] = dc;

                // Rosin turbulence noise + friction curve dv * exp(-3.5 * dv^2)
                const float rosin = nextPink() * (0.045f + 0.24f * scrapeAmt);
                const float dv = (vBow + rosin) - dc;
                const float friction = dv * std::exp(-3.2f * dv * dv);

                const float seed = (c == 0 ? seedL : seedR) * (0.09f + 0.08f * (1.f - morph));
                const float ov = (c == 0 ? overL : overR) * (0.18f * overblow);
                const float buzz = overblow > 0.01f ? (0.16f * overblow * std::sin(dc * 5.f)) : 0.f;
                const float nextVal = softClip(dc * fbGain + friction * (0.42f + 0.35f * morph) + seed + ov + buzz);
                writeStr(c, nextVal);

                // Comb-shaped pickup difference gives authentic sul ponticello <-> sul tasto timbre
                const float body = (dc - 0.55f * pick) * (0.85f + 0.35f * scan) + 0.25f * rosin * (0.3f + scrapeAmt);
                outS[c] = softClip(body * 1.15f);
            }
            l = outS[0];
            r = outS[1];
            break;
        }

        case 10: { // Algo 10 (2·3): Modal Resonator (6-mode stereo wood/bar/bell/plate/gong bank)
            const float malletAmt = std::clamp(-warp, 0.f, 1.f);
            const float driveAmt = std::clamp(warp, 0.f, 1.f);

            // Update 6x2 TPT SVF coefficients every 16 samples (0.33 ms)
            if ((fModTick++ & 15) == 0) {
                static constexpr float kMats[5][6] = {
                    { 1.00f, 2.00f, 3.00f, 4.00f, 5.00f, 6.00f }, // 0.00: Harmonic pipe / marimba
                    { 1.00f, 2.24f, 3.86f, 5.42f, 7.15f, 9.04f }, // 0.25: Hollow wood bar
                    { 1.00f, 2.00f, 2.40f, 3.00f, 4.00f, 5.33f }, // 0.50: Church bell
                    { 1.00f, 1.59f, 2.14f, 2.65f, 3.16f, 3.91f }, // 0.75: Metallic plate
                    { 1.00f, 1.37f, 1.89f, 2.47f, 3.23f, 4.19f }, // 1.00: Industrial gong
                };
                const float ms = std::clamp(scan, 0.f, 1.f) * 4.f;
                const int m0 = std::min(int(ms), 3);
                const float mf = ms - float(m0);

                const float baseQ = 6.f + 78.f * morph * morph;
                const float stretch = 1.f + 0.22f * std::max(0.f, span);
                const float nyq = 0.42f * kRateF;

                for (int m = 0; m < 6; ++m) {
                    const float ratio = kMats[m0][m] + (kMats[m0 + 1][m] - kMats[m0][m]) * mf;
                    const float rStretch = (m == 0) ? 1.f : std::pow(ratio, stretch);
                    const float stereoDet = 1.f + (0.004f + 0.032f * std::fabs(span)) * ((m & 1) ? 1.f : -1.f);
                    const float subShift = (span < -0.25f && m == 0) ? 0.5f : 1.f;
                    const float fL = hz * rStretch * subShift;
                    const float fR = fL * stereoDet;
                    const float qMode = std::max(2.5f, baseQ * std::pow(0.86f, float(m)));
                    const float tilt = std::pow(float(m + 1), -(1.15f - 0.85f * morph));

                    for (int c = 0; c < 2; ++c) {
                        const float fc = (c == 0) ? fL : fR;
                        if (fc >= nyq || fc < 18.f) {
                            fModAmp[c][m] = 0.f;
                            fModG[c][m] = 0.05f;
                            fModK[c][m] = 0.5f;
                            fModA1[c][m] = 1.f;
                            fModA2[c][m] = 0.f;
                            fModA3[c][m] = 0.f;
                        } else {
                            const float g = std::tan(kPi * fc / kRateF);
                            const float k = 1.f / qMode;
                            const float a1 = 1.f / (1.f + g * (g + k));
                            fModG[c][m] = g;
                            fModK[c][m] = k;
                            fModA1[c][m] = a1;
                            fModA2[c][m] = g * a1;
                            fModA3[c][m] = g * fModA2[c][m];
                            const float aa = (fc > 0.34f * kRateF) ? std::clamp((nyq - fc) / (0.08f * kRateF), 0.f, 1.f) : 1.f;
                            const float pitchComp = std::clamp(std::sqrt(360.f / std::max(fc, 40.f)), 0.55f, 2.2f);
                            fModAmp[c][m] = tilt * aa * pitchComp * (0.55f / std::sqrt(qMode * 0.25f + 1.f));
                        }
                    }
                }
            }

            // Continuous stereo exciter: friction noise + subtle pitched bow pulse + stochastic mallet impulses
            const float nL = nextPink();
            const float nR = nextPink();
            const float pulseFreq = std::clamp(hz * (1.f + 0.06f * driveAmt), 16.f, 10000.f);
            const float pOsc = fastSin01(fPh[0]);
            advance(0, pulseFreq / kRateF);

            // Stochastic mallet/rain impulses (rate rises with malletAmt)
            float impL = 0.f, impR = 0.f;
            const float prob = 0.00025f + 0.0055f * malletAmt * malletAmt;
            if (nextRand01() < prob) impL = (nextRand01() * 2.f - 1.f) * (2.5f + 5.5f * malletAmt);
            if (nextRand01() < prob) impR = (nextRand01() * 2.f - 1.f) * (2.5f + 5.5f * malletAmt);

            const float exL = nL * (0.55f + 0.35f * (1.f - malletAmt)) + pOsc * (0.14f + 0.16f * driveAmt) + impL;
            const float exR = nR * (0.55f + 0.35f * (1.f - malletAmt)) + pOsc * (0.14f + 0.16f * driveAmt) + impR;

            float sumL = 0.f, sumR = 0.f;
            for (int m = 0; m < 6; ++m) {
                if (fModAmp[0][m] > 0.f) {
                    const float v3 = exL - fModS2[0][m];
                    const float v1 = fModA1[0][m] * fModS1[0][m] + fModA2[0][m] * v3;
                    const float v2 = fModS2[0][m] + fModA2[0][m] * fModS1[0][m] + fModA3[0][m] * v3;
                    fModS1[0][m] = 2.f * v1 - fModS1[0][m];
                    fModS2[0][m] = 2.f * v2 - fModS2[0][m];
                    sumL += v1 * fModAmp[0][m];
                }
                if (fModAmp[1][m] > 0.f) {
                    const float v3 = exR - fModS2[1][m];
                    const float v1 = fModA1[1][m] * fModS1[1][m] + fModA2[1][m] * v3;
                    const float v2 = fModS2[1][m] + fModA2[1][m] * fModS1[1][m] + fModA3[1][m] * v3;
                    fModS1[1][m] = 2.f * v1 - fModS1[1][m];
                    fModS2[1][m] = 2.f * v2 - fModS2[1][m];
                    sumR += v1 * fModAmp[1][m];
                }
            }
            l = sumL * 0.78f;
            r = sumR * 0.78f;
            if (driveAmt > 0.005f) {
                const float dg = 1.f + 3.0f * driveAmt;
                l = l * (1.f - 0.5f * driveAmt) + std::sin(l * dg) * (0.58f * driveAmt);
                r = r * (1.f - 0.5f * driveAmt) + std::sin(r * dg) * (0.58f * driveAmt);
            }
            l = softClip(l);
            r = softClip(r);
            break;
        }

        case 11: { // Algo 11 (2·4): Through-Zero FM (2-pair stereo true linear TZFM)
            const float selfFb = std::clamp(-warp, 0.f, 1.f);
            const float crossFb = std::clamp(warp, 0.f, 1.f);

            // Smooth C:M ratio continuum from harmonic to metallic/industrial
            static constexpr float kRatios[8] = { 0.5f, 1.0f, 1.5f, 2.0f, 1.41421f, 3.0f, 3.14159f, 5.17f };
            const float rp = std::clamp(scan, 0.f, 1.f) * 7.f;
            const int r0 = std::min(int(rp), 6);
            const float ratio = kRatios[r0] + (kRatios[r0 + 1] - kRatios[r0]) * (rp - float(r0));

            // High-pitch index rolloff keeps TZFM clean at top octaves
            const float hiScale = std::clamp(1.f - (hz - 1800.f) / 9000.f, 0.22f, 1.f);
            const float index = (0.12f + 7.5f * morph * morph) * hiScale;

            // SPAN CCW: carrier stereo detune; SPAN CW: modulator ratio stereo offset
            const float carHzL = hz;
            const float carHzR = std::clamp(hz * (span < 0.f ? std::pow(2.f, (-span) * 0.22f / 12.f) : 1.002f),
                                            14.f, 16000.f);
            const float modRatioL = ratio;
            const float modRatioR = ratio * (span > 0.f ? (1.f + 0.35f * span) : (1.f + 0.005f * (-span)));
            const float modIncL = std::clamp(carHzL * modRatioL, 8.f, 18000.f) / kRateF;
            const float modIncR = std::clamp(carHzR * modRatioR, 8.f, 18000.f) / kRateF;

            // Modulators with self-feedback (WARP CCW) and cross-pair feedback (WARP CW)
            const float mPhL = fPh[1] + 0.28f * selfFb * fPrev[1] + 0.24f * crossFb * fPrev[2];
            const float mPhR = fPh[3] + 0.28f * selfFb * fPrev[3] + 0.24f * crossFb * fPrev[0];
            const float modL = fastSin01(mPhL);
            const float modR = fastSin01(mPhR);
            fPrev[1] = modL;
            fPrev[3] = modR;

            // True Through-Zero Linear FM: instantaneous frequency crosses 0 and runs backwards!
            const float skew = 1.f + 0.25f * crossFb * (modL - modR);
            const float carIncL = std::clamp((carHzL / kRateF) * (1.f + index * modL * skew), -0.45f, 0.45f);
            const float carIncR = std::clamp((carHzR / kRateF) * (1.f + index * modR / skew), -0.45f, 0.45f);

            const float cL = fastSin01(fPh[0]);
            const float cR = fastSin01(fPh[2]);
            fPrev[0] = cL;
            fPrev[2] = cR;

            advanceSigned(0, carIncL);
            advance(1, modIncL);
            advanceSigned(2, carIncR);
            advance(3, modIncR);

            // Subtle stereo carrier cross-blend for cohesive image
            l = softClip((cL * 0.85f + cR * 0.15f) * 0.88f);
            r = softClip((cR * 0.85f + cL * 0.15f) * 0.88f);
            break;
        }

        case 12: { // Algo 12 (2·5): Phase Distortion (PD kink + windowed resonant peaks + ring mod)
            const float ringAmt = std::clamp(-warp, 0.f, 1.f);
            const float edgeAmt = std::clamp(warp, 0.f, 1.f);

            // SPAN CCW: thick unison chorus detune; SPAN CW: dual-line harmonic stack (+0, +7, +12 st)
            float semi2 = 0.f;
            if (span < 0.f) {
                semi2 = span * 0.55f;
            } else {
                static constexpr float kStack[4] = { 0.08f, 7.f, 12.f, -12.f };
                const int idx = std::clamp(int(std::lround(span * 3.f)), 0, 3);
                semi2 = kStack[idx];
            }
            fSemiSm[0] += (semi2 - fSemiSm[0]) * (1.f / (0.018f * kRateF));

            const float hz1 = hz;
            const float hz2 = std::clamp(hz * std::pow(2.f, fSemiSm[0] / 12.f), 14.f, 16000.f);
            const float inc1L = hz1 / kRateF;
            const float inc1R = std::clamp(hz1 * (1.f + 0.003f * (0.4f + std::fabs(span))), 14.f, 16000.f) / kRateF;
            const float inc2L = hz2 / kRateF;
            const float inc2R = std::clamp(hz2 * (1.f - 0.0035f * (0.4f + std::fabs(span))), 14.f, 16000.f) / kRateF;

            // Band-limit PD sharpness at high notes
            const float hiLim = std::clamp(1.f - (hz - 1600.f) / 9000.f, 0.25f, 1.f);
            const float d = std::clamp(morph, 0.f, 1.f) * hiLim;
            const float maxRes = std::min(1.f + 9.5f * morph, std::max(1.5f, (0.38f * kRateF) / hz));

            auto evalPd = [&](float ph, float shape) -> float {
                // 0.00 Saw PD -> 0.25 Square PD -> 0.50 Double-Sine -> 0.75 Res Saw -> 1.00 Res Tri
                const float k = std::clamp(0.5f - 0.45f * d, 0.04f, 0.5f);
                auto kink = [&](float p, float kn) -> float {
                    return (p < kn) ? (0.5f * p / kn) : (0.5f + 0.5f * (p - kn) / (1.f - kn));
                };
                const float wSaw = -fastCos01(kink(ph, k));
                const float ph2 = (ph < 0.5f) ? kink(ph * 2.f, k) * 0.5f : (0.5f + kink((ph - 0.5f) * 2.f, k) * 0.5f);
                const float wSqr = -fastCos01(ph2);
                const float wDbl = -fastCos01(kink(ph, k) * (1.f + d));
                const float wResSaw = (1.f - ph) * (1.f - fastCos01(ph * maxRes)) * 0.72f - 0.36f * (1.f - ph);
                const float triEnv = (ph < 0.5f) ? (2.f * ph) : (2.f * (1.f - ph));
                const float wResTri = triEnv * (-fastCos01(ph * maxRes));

                const float s4 = shape * 4.f;
                if (s4 <= 1.f) return wSaw + (wSqr - wSaw) * s4;
                if (s4 <= 2.f) return wSqr + (wDbl - wSqr) * (s4 - 1.f);
                if (s4 <= 3.f) return wDbl + (wResSaw - wDbl) * (s4 - 2.f);
                return wResSaw + (wResTri - wResSaw) * (s4 - 3.f);
            };

            const float aL = evalPd(fPh[0], scan);
            const float aR = evalPd(fPh[1], scan);
            const float bL = evalPd(fPh[2], std::clamp(scan + 0.12f * std::fabs(span), 0.f, 1.f));
            const float bR = evalPd(fPh[3], std::clamp(scan - 0.10f * std::fabs(span), 0.f, 1.f));

            // Blend dual lines + optional CZ Ring Mod (WARP CCW) + hard-edge fold (WARP CW)
            float sL = (0.62f * aL + 0.45f * bL) * (1.f - 0.55f * ringAmt) + (aL * bL) * (0.95f * ringAmt);
            float sR = (0.62f * aR + 0.45f * bR) * (1.f - 0.55f * ringAmt) + (aR * bR) * (0.95f * ringAmt);
            if (edgeAmt > 0.005f) {
                const float fg = 1.f + 2.8f * edgeAmt;
                sL = sL * (1.f - 0.45f * edgeAmt) + std::sin(sL * fg) * (0.58f * edgeAmt);
                sR = sR * (1.f - 0.45f * edgeAmt) + std::sin(sR * fg) * (0.58f * edgeAmt);
            }
            l = softClip(sL * 0.85f);
            r = softClip(sR * 0.85f);

            advance(0, inc1L);
            advance(1, inc1R);
            advance(2, inc2L);
            advance(3, inc2R);
            break;
        }

        case 13: { // Algo 13 (2·6): Pulsar Cloud (Curtis Roads pulsar/grain synthesis)
            const float scatterAmt = std::clamp(-warp, 0.f, 1.f);
            const float fmFoldAmt = std::clamp(warp, 0.f, 1.f);

            // SPAN CCW: locked fundamental with wide formant split; SPAN CW: stereo pulsar rate split
            const float rateRatioR = (span > 0.f) ? (1.f + 0.25f * span * span + 0.006f * span)
                                                  : (1.f + 0.003f * (-span));
            const float incL = std::clamp(hz, 12.f, 8000.f) / kRateF;
            const float incR = std::clamp(hz * rateRatioR, 12.f, 8000.f) / kRateF;

            // Latch per-grain stochastic scatter on each pulsar cycle wrap
            const float nextPhL = fPh[0] + incL;
            if (nextPhL >= 1.f) {
                fGrainJit[0] = (nextRand01() * 2.f - 1.f) * scatterAmt;
                fGrainAmp[0] = 1.f - 0.35f * scatterAmt * nextRand01();
            }
            const float nextPhR = fPh[1] + incR;
            if (nextPhR >= 1.f) {
                fGrainJit[1] = (nextRand01() * 2.f - 1.f) * scatterAmt;
                fGrainAmp[1] = 1.f - 0.35f * scatterAmt * nextRand01();
            }

            // Duty cycle (0.14 sparse clicks .. 1.0 continuous) + overlapping 2nd stream above SCAN=0.45
            const float duty = 0.14f + 0.86f * scan;
            const float overlapMix = std::clamp((scan - 0.45f) * 1.6f, 0.f, 0.85f);
            const float baseForm = 1.2f * std::pow(11.5f, morph); // 1.2x .. 13.8x
            const float maxForm = std::max(1.2f, (0.38f * kRateF) * duty / std::max(hz, 20.f));

            auto evalPulsar = [&](float ph, float formMult, float fm) -> float {
                if (ph >= duty) return 0.f;
                const float u = ph / duty;
                const float win = 0.5f * (1.f - fastCos01(u)); // Hann window: 100% click-free
                const float mod = fm > 0.005f ? (0.45f * fm * fastSin01(u * formMult * 1.5f)) : 0.f;
                const float car = fastSin01(u * formMult + mod);
                return win * car;
            };

            const float fSplitL = std::pow(2.f, -span * 0.35f + fGrainJit[0] * 0.65f);
            const float fSplitR = std::pow(2.f, +span * 0.35f + fGrainJit[1] * 0.65f);
            const float formL = std::clamp(baseForm * fSplitL, 1.f, maxForm);
            const float formR = std::clamp(baseForm * fSplitR, 1.f, maxForm);

            float pL = evalPulsar(fPh[0], formL, fmFoldAmt) * fGrainAmp[0];
            float pR = evalPulsar(fPh[1], formR, fmFoldAmt) * fGrainAmp[1];

            if (overlapMix > 0.005f) {
                const float phL2 = fPh[0] + 0.5f >= 1.f ? (fPh[0] - 0.5f) : (fPh[0] + 0.5f);
                const float phR2 = fPh[1] + 0.5f >= 1.f ? (fPh[1] - 0.5f) : (fPh[1] + 0.5f);
                pL += evalPulsar(phL2, std::min(formL * 1.25f, maxForm), fmFoldAmt) * overlapMix * 0.72f;
                pR += evalPulsar(phR2, std::min(formR * 0.80f, maxForm), fmFoldAmt) * overlapMix * 0.72f;
            }

            // Duty-cycle RMS compensation so narrow pulsar trains remain audible and punchy
            const float comp = 1.f / std::sqrt(std::max(0.22f, duty));
            l = pL * comp * 0.82f;
            r = pR * comp * 0.82f;
            if (fmFoldAmt > 0.005f) {
                const float fg = 1.f + 2.6f * fmFoldAmt;
                l = l * (1.f - 0.45f * fmFoldAmt) + std::sin(l * fg) * (0.55f * fmFoldAmt);
                r = r * (1.f - 0.45f * fmFoldAmt) + std::sin(r * fg) * (0.55f * fmFoldAmt);
            }
            l = softClip(l);
            r = softClip(r);

            advance(0, incL);
            advance(1, incR);
            break;
        }

        case 14: { // Algo 14 (2·7): Chaos Attractor (pitch-tracked dual stereo Rössler oscillator)
            const float syncAmt = std::clamp(-warp, 0.f, 1.f);
            const float foldAmt = std::clamp(warp, 0.f, 1.f);

            // Pitch-tracking phase oscillator for WARP CCW chaos sync lock
            const float syncOsc = fastSin01(fPh[0]);
            advance(0, std::clamp(hz, 16.f, 10000.f) / kRateF);

            // Rössler bifurcation: c = 2.3 (clean limit cycle) -> 3.8 (period-2/4) -> 6.4 (full chaos)
            const float aParam = 0.20f + 0.05f * morph;
            const float bParam = 0.20f;
            const float cParam = 2.35f + 4.15f * morph;

            // Scale integration step so natural orbital angular frequency (~1 rad/unit) tracks hz!
            const float dtBase = std::min(kTwoPi * hz / kRateF, 0.34f);
            const float dtL = dtBase * 0.5f; // 2 sub-steps per sample
            const float detR = (span >= 0.f) ? (1.f + 0.015f + 0.16f * span) : (1.f + 0.006f * (-span));
            const float dtR = std::min(dtBase * detR, 0.36f) * 0.5f;
            const float couple = (span < 0.f) ? (0.18f * (-span)) : (0.04f * (1.f - span));

            for (int sub = 0; sub < 2; ++sub) {
                const float x0 = fCx[0], x1 = fCx[1];
                for (int c = 0; c < 2; ++c) {
                    const float dt = (c == 0) ? dtL : dtR;
                    float x = fCx[c], y = fCy[c], z = fCz[c];
                    const float otherX = (c == 0) ? x1 : x0;
                    const float syncForce = syncAmt * 1.65f * syncOsc;

                    const float dx1 = -y - z + couple * (otherX - x) + syncForce;
                    const float dy1 = x + aParam * y;
                    const float dz1 = bParam + z * (x - cParam);

                    // Midpoint (RK2) step for tight pitch tracking and numerical stability
                    const float xm = x + 0.5f * dt * dx1;
                    const float ym = y + 0.5f * dt * dy1;
                    const float zm = std::clamp(z + 0.5f * dt * dz1, -2.f, 32.f);

                    x += dt * (-ym - zm + couple * (otherX - xm) + syncForce);
                    y += dt * (xm + aParam * ym);
                    z += dt * (bParam + zm * (xm - cParam));

                    if (!(x >= -36.f && x <= 36.f) || !(y >= -36.f && y <= 36.f) || !(z >= -48.f && z <= 48.f)) {
                        x = c == 0 ? 0.6f : -0.5f;
                        y = 0.15f;
                        z = 0.08f;
                    }
                    fCx[c] = x;
                    fCy[c] = y;
                    fCz[c] = z;
                }
            }

            // SCAN selects phase-portrait projection: X (smooth) -> X+Y (gritty) -> Z bursts (industrial spikes)
            float rawS[2];
            for (int c = 0; c < 2; ++c) {
                const float px = fCx[c] * 0.14f;
                const float py = fCy[c] * 0.14f;
                const float pz = (fCz[c] - 0.6f) * 0.11f;
                float proj = 0.f;
                if (scan <= 0.5f) {
                    const float t = scan * 2.f;
                    proj = px * (1.f - 0.35f * t) + py * (0.75f * t);
                } else {
                    const float t = (scan - 0.5f) * 2.f;
                    proj = (0.65f * px + 0.75f * py) * (1.f - 0.55f * t) + pz * (1.15f * t);
                }
                // DC block (essential for Z-axis bursts)
                const float dc = proj - fChaosDcX[c] + 0.995f * fChaosDcY[c];
                fChaosDcX[c] = proj;
                fChaosDcY[c] = dc;
                rawS[c] = dc;
            }
            l = rawS[0];
            r = rawS[1];
            if (foldAmt > 0.005f) {
                const float fg = 1.f + 3.2f * foldAmt;
                const float ring = l * r * 1.4f;
                l = l * (1.f - 0.55f * foldAmt) + (std::sin(l * fg) * 0.7f + ring * 0.3f) * foldAmt;
                r = r * (1.f - 0.55f * foldAmt) + (std::sin(r * fg) * 0.7f - ring * 0.3f) * foldAmt;
            }
            l = softClip(l * 0.92f);
            r = softClip(r * 0.92f);
            break;
        }

        case 15: { // Algo 15 (2·8): Aero Noise (stereo dual-band tuned wind / crackle / shortwave resonator)
            const float gustAmt = std::clamp(-warp, 0.f, 1.f);
            const float radioAmt = std::clamp(warp, 0.f, 1.f);

            // Organic wind gust random walk
            const float wNoise = nextRand01() * 2.f - 1.f;
            fGust += (wNoise - fGust) * (0.00045f + 0.0022f * gustAmt);
            const float gustPitch = std::pow(2.f, fGust * gustAmt * 1.4f);
            const float gustGain = 1.f + gustAmt * std::clamp(fGust * 1.8f, -0.55f, 0.75f);

            // Update 4 Cytomic TPT SVF bandpass filters every 16 samples
            if ((fAeroTick++ & 15) == 0) {
                // Q: 0.85 (wide wind/ocean) -> 56.0 (singing tuned harmonic flute/whistle)
                const float q = 0.85f * std::pow(66.f, morph);
                const float k = 1.f / q;
                const float nyq = 0.42f * kRateF;

                // Companion interval from SPAN: CCW = sub/detune, CW = unison -> 5th -> octave -> 12th
                float compMultL = 1.f, compMultR = 1.f;
                if (span < 0.f) {
                    compMultL = 0.5f; // sub-octave resonance
                    compMultR = std::pow(2.f, span * 0.35f / 12.f);
                } else {
                    static constexpr float kHarm[4] = { 1.003f, 1.4983f, 2.0f, 2.9966f };
                    const float sp = span * 3.f;
                    const int i0 = std::min(int(sp), 2);
                    const float sf = sp - float(i0);
                    compMultL = kHarm[i0] + (kHarm[i0 + 1] - kHarm[i0]) * sf;
                    compMultR = compMultL * (1.f + 0.012f * span);
                }

                const float freqs[4] = {
                    std::clamp(hz * gustPitch, 28.f, nyq),
                    std::clamp(hz * (1.f + 0.006f + 0.018f * std::fabs(span)) * gustPitch, 28.f, nyq),
                    std::clamp(hz * compMultL * gustPitch, 28.f, nyq),
                    std::clamp(hz * compMultR * gustPitch, 28.f, nyq),
                };
                for (int i = 0; i < 4; ++i) {
                    const float g = std::tan(kPi * freqs[i] / kRateF);
                    const float a1 = 1.f / (1.f + g * (g + k));
                    fAeroG[i] = g;
                    fAeroK[i] = k;
                    fAeroA1[i] = a1;
                    fAeroA2[i] = g * a1;
                    fAeroA3[i] = g * fAeroA2[i];
                }
            }

            // Excitation source across SCAN: dark brown -> pink wind -> vinyl/geiger crackle -> crisp white
            auto genExc = [&]() -> float {
                const float white = nextRand01() * 2.f - 1.f;
                const float pink = nextPink();
                fBrown = std::clamp(fBrown * 0.988f + white * 0.09f, -1.f, 1.f);
                const float dust = (nextRand01() < (0.0018f + 0.0045f * scan)) ? (white * 3.2f) : (pink * 0.42f);
                const float s3 = scan * 3.f;
                if (s3 <= 1.f) return fBrown * 1.4f * (1.f - s3) + pink * s3;
                if (s3 <= 2.f) return pink * (2.f - s3) + dust * (s3 - 1.f);
                return dust * (3.f - s3) + white * 0.72f * (s3 - 2.f);
            };

            const float exL = genExc() * gustGain;
            const float exR = genExc() * gustGain;

            auto runBp = [&](int idx, float x) -> float {
                const float v3 = x - fAeroS2[idx];
                const float v1 = fAeroA1[idx] * fAeroS1[idx] + fAeroA2[idx] * v3;
                const float v2 = fAeroS2[idx] + fAeroA2[idx] * fAeroS1[idx] + fAeroA3[idx] * v3;
                fAeroS1[idx] = 2.f * v1 - fAeroS1[idx];
                fAeroS2[idx] = 2.f * v2 - fAeroS2[idx];
                return v1;
            };

            const float compGain = 0.32f + 0.55f * std::fabs(span);
            const float pitchComp = std::clamp(std::sqrt(700.f / std::max(hz, 40.f)), 0.55f, 3.0f);
            const float qNorm = std::sqrt(std::max(0.015f, fAeroK[0])) * pitchComp * 1.15f;
            float sL = (runBp(0, exL) + runBp(2, exL) * compGain) * qNorm;
            float sR = (runBp(1, exR) + runBp(3, exR) * compGain) * qNorm;

            // WARP CW: shortwave radio / metallic ring modulation against pitch-tracked carrier
            if (radioAmt > 0.005f) {
                const float carHz = std::clamp(hz * (1.5f + 2.5f * radioAmt), 20.f, 14000.f);
                const float carL = fastSin01(fPh[0]);
                const float carR = fastCos01(fPh[0]);
                advance(0, carHz / kRateF);
                sL = sL * (1.f - 0.55f * radioAmt) + (sL * carL * 1.8f) * radioAmt;
                sR = sR * (1.f - 0.55f * radioAmt) + (sR * carR * 1.8f) * radioAmt;
            }
            l = softClip(sL);
            r = softClip(sR);
            break;
        }

        case 16: { // Algo 16 (3·1): Scanned Synthesis (64-mass sub-audio spring-damper ring)
            const float hammerAmt = std::clamp(-warp, 0.f, 1.f);
            const float nlAmt = std::clamp(warp, 0.f, 1.f);

            // Step sub-audio physical mass-spring ring at ~375 Hz (every 128 samples -> tiny CPU!)
            if ((fScanTick++ & 127) == 0) {
                const float kSpring = 0.014f + 0.145f * morph * morph;
                const float kCenter = 0.002f + 0.015f * scan;
                const float damp = 0.9965f - 0.014f * (1.f - scan);
                const float kNl = 0.16f * nlAmt;

                float mean = 0.f, energy = 0.f;
                float nextPos[64];
                for (int i = 0; i < 64; ++i) {
                    const float pL = fScanPos[(i + 63) & 63];
                    const float pC = fScanPos[i];
                    const float pR = fScanPos[(i + 1) & 63];
                    const float dL = pL - pC;
                    const float dR = pR - pC;
                    // Heterogeneous mass profile along the ring shaped by SCAN
                    const float mass = 1.f + (0.65f - 0.45f * scan) * fastSin01(float(i) / 64.f);
                    float force = kSpring * (dL + dR) - kCenter * pC;
                    if (kNl > 0.001f) {
                        force += kNl * (dL * dL * dL + dR * dR * dR);
                    }
                    fScanVel[i] = std::clamp((fScanVel[i] + force / mass) * damp, -2.5f, 2.5f);
                    nextPos[i] = std::clamp(pC + fScanVel[i], -2.5f, 2.5f);
                    mean += nextPos[i];
                }
                mean *= (1.f / 64.f);
                for (int i = 0; i < 64; ++i) {
                    fScanPos[i] = nextPos[i] - mean;
                    energy += fScanPos[i] * fScanPos[i];
                }
                const float rms = std::sqrt(energy * (1.f / 64.f));

                // Virtual finger/hammer excitation: keeps ring organically alive & responds to WARP CCW
                const int strikePeriod = std::max(6, int(52.f - 44.f * hammerAmt));
                if (++fScanStrikeCnt >= strikePeriod || rms < 0.08f) {
                    fScanStrikeCnt = 0;
                    fScanStrikePos = (fScanStrikePos + 11 + int(nextRand01() * 19.f)) & 63;
                    const float amp = (rms < 0.08f ? 0.45f : (0.16f + 0.48f * hammerAmt)) *
                                      (nextRand01() < 0.5f ? 1.f : -1.f);
                    const float widthInv = 0.08f + 0.28f * morph;
                    for (int i = 0; i < 64; ++i) {
                        int dist = std::abs(i - fScanStrikePos);
                        if (dist > 32) dist = 64 - dist;
                        fScanVel[i] += amp * std::exp(-widthInv * float(dist * dist));
                    }
                }
                // Smooth automatic RMS normalization so output stays steady as waves evolve
                const float targetNorm = 0.58f / std::max(rms, 0.06f);
                fScanNorm += (std::clamp(targetNorm, 0.25f, 4.5f) - fScanNorm) * 0.12f;
            }

            // Audio-rate stereo scanners reading the living 64-mass ring
            const float detR = (span >= 0.f) ? (1.f + 0.004f + 0.018f * span) : (1.f + 0.002f * (-span));
            const float incL = std::clamp(hz, 14.f, 12000.f) / kRateF;
            const float incR = std::clamp(hz * detR, 14.f, 12000.f) / kRateF;
            const float phOffR = (span < 0.f) ? (0.5f * (-span)) : (0.12f + 0.26f * span);

            auto sampleRing = [&](float ph) -> float {
                float p = ph - std::floor(ph);
                const float x = p * 64.f;
                const int i1 = int(x) & 63;
                const int i0 = (i1 + 63) & 63;
                const int i2 = (i1 + 1) & 63;
                const int i3 = (i1 + 2) & 63;
                const float t = x - float(int(x));
                const float y0 = fScanPos[i0], y1 = fScanPos[i1], y2 = fScanPos[i2], y3 = fScanPos[i3];
                const float c0 = y1;
                const float c1 = 0.5f * (y2 - y0);
                const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
                const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                return ((c3 * t + c2) * t + c1) * t + c0;
            };

            float sL = sampleRing(fPh[0]) * fScanNorm;
            float sR = sampleRing(fPh[1] + phOffR) * fScanNorm;
            if (nlAmt > 0.005f) {
                const float fg = 1.f + 2.4f * nlAmt;
                sL = sL * (1.f - 0.45f * nlAmt) + std::sin(sL * fg) * (0.58f * nlAmt);
                sR = sR * (1.f - 0.45f * nlAmt) + std::sin(sR * fg) * (0.58f * nlAmt);
            }
            l = softClip(sL * 0.92f);
            r = softClip(sR * 0.92f);
            advance(0, incL);
            advance(1, incR);
            break;
        }

        case 17: { // Algo 17 (3·2): Stochastic Walk (Dynamic Stochastic Breakpoint Synthesis)
            const float smoothAmt = std::clamp(-warp, 0.f, 1.f);
            const float crunchAmt = std::clamp(warp, 0.f, 1.f);

            // Active breakpoint count 4..12 driven by SCAN
            const int nPts = std::clamp(4 + int(std::lround(scan * 8.f)), 4, kGenMaxPts);
            const float detR = (span > 0.f) ? (1.f + 0.005f + 0.035f * span) : (1.f + 0.002f * (-span));
            const float incL = std::clamp(hz, 14.f, 8000.f) / kRateF;
            const float incR = std::clamp(hz * detR, 14.f, 8000.f) / kRateF;
            const float incs[2] = { incL, incR };

            auto mirror = [](float v, float lo, float hi) -> float {
                if (v > hi) v = hi - (v - hi);
                if (v < lo) v = lo + (lo - v);
                return std::clamp(v, lo, hi);
            };
            // Soft heavy-tailed Cauchy-like step in [-1, 1]
            auto stochStep = [&]() -> float {
                const float u = nextRand01() * 2.f - 1.f;
                return (u * (0.55f + 0.45f * u * u));
            };

            float outS[2];
            for (int c = 0; c < 2; ++c) {
                const float nextP = fPh[c] + incs[c];
                if (nextP >= 1.f) {
                    // Apply per-cycle random walk to amplitude & time breakpoints!
                    const float ampStep = (0.015f + 0.34f * morph * morph) * (1.f + 0.35f * crunchAmt);
                    const float dtStep = 0.01f + 0.28f * scan;
                    const float ampBar = 0.55f + 0.45f * morph;
                    float sumDt = 0.f;
                    for (int k = 0; k < nPts; ++k) {
                        if (c == 1 && span < 0.f) {
                            // Tight stereo lock when SPAN CCW
                            const float lock = -span;
                            fGenAmp[1][k] = fGenAmp[1][k] * (1.f - 0.65f * lock) + fGenAmp[0][k] * (0.65f * lock);
                            fGenDt[1][k] = fGenDt[1][k] * (1.f - 0.65f * lock) + fGenDt[0][k] * (0.65f * lock);
                        }
                        fGenAmp[c][k] = mirror(fGenAmp[c][k] + stochStep() * ampStep, -ampBar, ampBar);
                        fGenDt[c][k] = mirror(fGenDt[c][k] + stochStep() * dtStep, 0.22f, 2.2f);
                        sumDt += fGenDt[c][k];
                    }
                    // Ensure non-degenerate wave energy so random walk never collapses to flat 0
                    float maxA = 0.f;
                    for (int k = 0; k < nPts; ++k) maxA = std::max(maxA, std::fabs(fGenAmp[c][k]));
                    if (maxA < 0.28f) {
                        const float boost = 0.45f / std::max(maxA, 0.05f);
                        for (int k = 0; k < nPts; ++k)
                            fGenAmp[c][k] = std::clamp(fGenAmp[c][k] * boost, -1.f, 1.f);
                    }
                    float acc = 0.f;
                    const float invSum = 1.f / std::max(sumDt, 1e-4f);
                    for (int k = 0; k < nPts; ++k) {
                        fGenT[c][k] = acc;
                        acc += fGenDt[c][k] * invSum;
                    }
                    fGenT[c][nPts] = 1.f;
                    fGenCurPts[c] = nPts;
                }

                const float ph = fPh[c];
                const int pts = fGenCurPts[c];
                int seg = 0;
                while (seg + 1 < pts && ph >= fGenT[c][seg + 1]) ++seg;
                const float t0 = fGenT[c][seg];
                const float t1 = fGenT[c][seg + 1];
                const float u = std::clamp((ph - t0) / std::max(t1 - t0, 1e-5f), 0.f, 1.f);
                const float a0 = fGenAmp[c][seg];
                const float a1 = fGenAmp[c][(seg + 1) % pts];

                // WARP CCW: smooth cosine interpolation; 0: linear; CW: sharp stepped/folded grit
                float uInterp = u;
                if (smoothAmt > 0.005f) {
                    const float uCos = 0.5f * (1.f - fastCos01(u * 0.5f));
                    uInterp = u + (uCos - u) * smoothAmt;
                } else if (crunchAmt > 0.005f) {
                    const float uStep = u < 0.5f ? (u * (1.f - 0.85f * crunchAmt))
                                                 : (1.f - (1.f - u) * (1.f - 0.85f * crunchAmt));
                    uInterp = uStep;
                }
                float s = a0 + (a1 - a0) * uInterp;
                if (crunchAmt > 0.005f) {
                    s = s * (1.f - 0.4f * crunchAmt) + std::sin(s * (1.f + 3.2f * crunchAmt)) * (0.6f * crunchAmt);
                }
                // DC blocker
                const float dc = s - fChaosDcX[c] + 0.995f * fChaosDcY[c];
                fChaosDcX[c] = s;
                fChaosDcY[c] = dc;
                outS[c] = softClip(dc * 0.92f);
            }
            l = outS[0];
            r = outS[1];
            advance(0, incL);
            advance(1, incR);
            break;
        }

        case 18: { // Algo 18 (3·3): Wave Terrain Synthesis (2D stereo orbit on 3D topographical surface)
            const float driftAmt = std::clamp(-warp, 0.f, 1.f);
            const float reliefAmt = std::clamp(warp, 0.f, 1.f);

            // Slow autonomous orbit center wander across the 3D terrain (WARP CCW)
            fOrbitPh += (0.07f + 0.85f * driftAmt * driftAmt) / kRateF;
            if (fOrbitPh >= 1.f) fOrbitPh -= 1.f;
            const float cx = 0.65f * driftAmt * fastSin01(fOrbitPh);
            const float cy = 0.65f * driftAmt * fastSin01(fOrbitPh * 1.414f + 0.19f);

            // Orbit radius (gently capped at high pitches to keep harmonics clean)
            const float hiLim = std::clamp(1.f - (hz - 2000.f) / 9000.f, 0.35f, 1.f);
            const float rad = (0.28f + 1.32f * morph) * hiLim;

            // SPAN CCW: tilted elliptical stereo orbit; SPAN CW: Lissajous figure-8 / 3:2 / 2:1 knots
            const float ecc = (span < 0.f) ? (0.35f + 0.65f * (1.f + span)) : 1.0f;
            const float yMult = (span > 0.f) ? (1.f + std::round(span * 3.f) * 0.5f) : 1.0f;
            const float rot = 0.15f + 0.65f * std::fabs(span);
            const float cRot = std::cos(rot), sRot = std::sin(rot);

            const float incL = std::clamp(hz, 14.f, 12000.f) / kRateF;
            const float incR = std::clamp(hz * (1.f + 0.0025f + 0.008f * std::fabs(span)), 14.f, 12000.f) / kRateF;

            auto evalTerrain = [&](float x, float y) -> float {
                const float r2 = x * x + y * y;
                const float r = std::sqrt(r2 + 1e-6f);
                // 4 distinct 3D mathematical landscapes morphed by SCAN:
                // 0.00: Harmonic Peaks & Valleys
                const float t0 = std::sin(kPi * x) * std::cos(kPi * y) * std::exp(-0.16f * r2) +
                                 0.35f * std::sin(kPi * 1.5f * (x - y));
                // 0.33: Concentric Pond Ripples
                const float t1 = std::cos(kPi * 2.1f * r) / (1.f + 0.32f * r2);
                // 0.66: Hyperbolic Saddle & Interference Lattice
                const float t2 = std::sin(kPi * 0.72f * (x * x - y * y)) * std::cos(kPi * 0.85f * x * y);
                // 1.00: Volcanic Crater & Asymmetric Ridges
                const float angProxy = (x * x - y * y) / (r2 + 0.25f);
                const float t3 = std::sin(kPi * (2.3f * r - 0.5f)) * (0.55f + 0.45f * angProxy) +
                                 0.35f * std::sin(kPi * 2.f * x * y);

                const float s3 = scan * 3.f;
                if (s3 <= 1.f) return t0 + (t1 - t0) * s3;
                if (s3 <= 2.f) return t1 + (t2 - t1) * (s3 - 1.f);
                return t2 + (t3 - t2) * (s3 - 2.f);
            };

            const float uxL = rad * fastCos01(fPh[0]);
            const float uyL = rad * ecc * fastSin01(fPh[0] * yMult);
            const float uxR = rad * fastCos01(fPh[1] + 0.08f);
            const float uyR = rad * ecc * fastSin01((fPh[1] + 0.08f) * yMult);

            // Stereo opposite tilt/rotation across the 3D surface
            const float xL = cx + uxL * cRot - uyL * sRot;
            const float yL = cy + uxL * sRot + uyL * cRot;
            const float xR = cx + uxR * cRot + uyR * sRot;
            const float yR = cy - uxR * sRot + uyR * cRot;

            float zL = evalTerrain(xL, yL);
            float zR = evalTerrain(xR, yR);
            if (reliefAmt > 0.005f) {
                const float fg = 1.f + 2.8f * reliefAmt;
                zL = zL * (1.f - 0.5f * reliefAmt) + std::sin(zL * fg) * (0.65f * reliefAmt);
                zR = zR * (1.f - 0.5f * reliefAmt) + std::sin(zR * fg) * (0.65f * reliefAmt);
            }
            // DC block (off-center 3D orbits can have non-zero mean Z)
            const float dcL = zL - fChaosDcX[0] + 0.996f * fChaosDcY[0];
            fChaosDcX[0] = zL; fChaosDcY[0] = dcL;
            const float dcR = zR - fChaosDcX[1] + 0.996f * fChaosDcY[1];
            fChaosDcX[1] = zR; fChaosDcY[1] = dcR;

            l = softClip(dcL * 0.95f);
            r = softClip(dcR * 0.95f);
            advance(0, incL);
            advance(1, incR);
            break;
        }

        case 19: { // Algo 19 (3·4): Feedback Loop (self-modulating nonlinear stereo delay feedback network)
            const float selfModAmt = std::clamp(-warp, 0.f, 1.f);
            const float crossChaos = std::clamp(warp, 0.f, 1.f);

            // Stereo loop intervals from SPAN (CCW tight coupled; CW fifth/octave/asymmetric tension)
            const float ratioR = (span < 0.f) ? (1.f + 0.006f * (-span))
                                              : (1.f + 0.5f * span * span + 0.015f * span);
            const float hzL = std::clamp(hz, 18.f, 6000.f);
            const float hzR = std::clamp(hz * ratioR, 18.f, 6000.f);
            const float tgtDL = std::clamp(kRateF / hzL, 8.f, float(kStrMax - 64));
            const float tgtDR = std::clamp(kRateF / hzR, 8.f, float(kStrMax - 64));
            fStrDelaySm[0] += (tgtDL - fStrDelaySm[0]) * (1.f / (0.012f * kRateF));
            fStrDelaySm[1] += (tgtDR - fStrDelaySm[1]) * (1.f / (0.012f * kRateF));

            // Self-modulating delay pointer: loop output directly bends its own delay time!
            const float modDepthL = fStrDelaySm[0] * (0.02f + 0.32f * selfModAmt);
            const float modDepthR = fStrDelaySm[1] * (0.02f + 0.32f * selfModAmt);
            const float tapL = readStr(0, std::clamp(fStrDelaySm[0] + modDepthL * fFbLast[0], 4.f, float(kStrMax - 8)));
            const float tapR = readStr(1, std::clamp(fStrDelaySm[1] - modDepthR * fFbLast[1], 4.f, float(kStrMax - 8)));

            // Cross-channel feedback coupling matrix
            const float xCoup = (span < 0.f) ? (0.35f * (-span)) : (0.14f + 0.24f * span);
            const float mixIn[2] = {
                tapL * (1.f - xCoup) + tapR * xCoup,
                tapR * (1.f - xCoup) - tapL * xCoup,
            };

            // Subtle pitch-locked excitation seed + pink thermal noise ensures instant self-oscillation
            const float seedOsc = fastSin01(fPh[0]);
            advance(0, hzL / kRateF);

            const float lpAlpha = std::clamp(0.08f + 0.84f * scan, 0.08f, 0.94f);
            const float fbDrive = 1.02f + 0.85f * morph;
            const float ringCross = fFbLast[0] * fFbLast[1] * (0.65f * crossChaos);

            float outS[2];
            for (int c = 0; c < 2; ++c) {
                fStrLp[c] += (mixIn[c] - fStrLp[c]) * lpAlpha;
                const float dc = fStrLp[c] - fStrDcX[c] + 0.994f * fStrDcY[c];
                fStrDcX[c] = fStrLp[c];
                fStrDcY[c] = dc;

                const float noiseFloor = nextPink() * (0.025f + 0.055f * morph);
                const float seed = seedOsc * (0.06f * (1.f - 0.5f * morph)) * (c == 0 ? 1.f : -1.f);
                const float x = dc * fbDrive + noiseFloor + seed + (c == 0 ? ringCross : -ringCross);
                // Asymmetric waveshaper + Chebyshev-like fold inside the feedback loop
                const float shaped = softClip(x + 0.32f * morph * std::sin(x * 3.2f) + 0.10f * x * x);
                writeStr(c, shaped);
                fFbLast[c] = shaped;
                outS[c] = shaped * 0.86f;
            }
            l = softClip(outS[0]);
            r = softClip(outS[1]);
            break;
        }

        case 20: { // Algo 20 (3·5): Shift-Reg Chaos (dual-VCO + 8-bit XOR shift register [Free/Clock] + PWM + SVF)
            const float lpBpAmt = std::clamp(-warp, 0.f, 1.f);
            const float hpXorAmt = std::clamp(warp, 0.f, 1.f);
            const bool dualReg = (span > 0.f);
            const float stereoSplit = std::fabs(span);

            // Stereo 8-bit XOR shift register + dual triangle-core VCOs
            float outS[2];
            for (int c = 0; c < 2; ++c) {
                const float regCv = fSrCv[dualReg ? c : 0];
                const float det1 = (c == 0) ? 1.f : (1.f + 0.003f + 0.012f * stereoSplit);
                // OSC 1 (tracks BASIS + shift-register FM scaled by MORPH)
                const float fm1 = morph * 1.15f * regCv;
                const float hz1 = std::clamp(hz * det1 * std::pow(2.f, fm1), 16.f, 14000.f);
                const float inc1 = hz1 / kRateF;

                // OSC 2: Unclocked = free sub-audio -> audio-rate clock + self-FM;
                //        Clocked   = musical PWM ratio while host-BPM clock advances shift register
                float hz2 = 0.f;
                bool clockEdge = false;
                if (!genClocked) {
                    // Sub-audio (~0.6 Hz) up through audio-rate cross-FM (3.2x hz)
                    const float base2 = 0.6f * std::pow(std::max(10.f, hz * 3.2f / 0.6f), scan);
                    const float det2 = (c == 0) ? 1.f : (1.f + 0.018f + 0.22f * stereoSplit);
                    hz2 = std::clamp(base2 * det2 * std::pow(2.f, morph * 1.65f * regCv), 0.35f, 14000.f);
                    const float nextPh2 = fPh[c == 0 ? 1 : 3] + hz2 / kRateF;
                    if (nextPh2 >= 1.f) clockEdge = true;
                } else {
                    // Clocked shift register: strictly locked to host BPM division from SCAN
                    const int divIdx = scanSyncDivIndex(scan);
                    float clkHz = divHz(divIdx, tempoBpm);
                    if (c == 1 && dualReg) clkHz *= (1.f + 0.5f * std::round(span * 2.f));
                    fSrClkPh[c] += clkHz / kRateF;
                    if (fSrClkPh[c] >= 1.f) {
                        fSrClkPh[c] -= std::floor(fSrClkPh[c]);
                        clockEdge = true;
                    }
                    // OSC 2 tracks musical harmonic PWM ratio in Clocked mode
                    const float pwmRatio = (c == 0) ? (0.502f + 0.5f * morph) : (0.506f + 0.5f * morph + 0.25f * stereoSplit);
                    hz2 = std::clamp(hz * pwmRatio, 14.f, 12000.f);
                }

                const float ph1 = fPh[c == 0 ? 0 : 2];
                const float ph2 = fPh[c == 0 ? 1 : 3];
                const float tri1 = (ph1 < 0.5f) ? (4.f * ph1 - 1.f) : (3.f - 4.f * ph1);
                const float tri2 = (ph2 < 0.5f) ? (4.f * ph2 - 1.f) : (3.f - 4.f * ph2);
                const uint8_t b1 = (tri1 > 0.f) ? 1u : 0u;
                const uint8_t b2 = (tri2 > 0.f) ? 1u : 0u;

                if (clockEdge && (c == 0 || dualReg)) {
                    const uint8_t bit7 = (fSrReg[c] >> 7) & 1u;
                    const uint8_t newBit = (morph > 0.04f) ? (b1 ^ bit7) : b1;
                    fSrReg[c] = uint8_t(((fSrReg[c] << 1) | newBit) & 0xFFu);
                    if (fSrReg[c] == 0) fSrReg[c] = 0x01u; // anti-lockup
                    const int dac3 = ((fSrReg[c] >> 5) & 1) + (((fSrReg[c] >> 6) & 1) << 1) +
                                     (((fSrReg[c] >> 7) & 1) << 2);
                    fSrRaw[c] = (float(dac3) / 3.5f) - 1.f;
                }
                // 0.35 ms analog op-amp slew on R-2R DAC output
                fSrCv[c] += (fSrRaw[c] - fSrCv[c]) * (1.f / (0.00035f * kRateF));

                // Soft-edged comparator PWM + optional audio-rate XOR logic injection (WARP CW)
                const float pwm = softClip((tri1 - tri2) * (3.2f + 4.5f * morph));
                const float xorAudio = ((b1 ^ b2) ? 1.f : -1.f) * (0.48f * hpXorAmt);
                const float rawSig = pwm * 0.65f + tri1 * 0.25f + fSrCv[dualReg ? c : 0] * 0.22f + xorAudio;

                // Stereo Cytomic TPT SVF modulated by shift-register CV + MORPH
                const float baseCut = 180.f * std::pow(45.f, 0.25f + 0.65f * morph);
                const float cutHz = std::clamp(baseCut * std::pow(2.f, fSrCv[dualReg ? c : 0] * (1.2f + 2.2f * morph)) *
                                               (c == 0 ? 1.f : (1.f + 0.14f * stereoSplit)), 45.f, 0.40f * kRateF);
                const float g = std::tan(kPi * cutHz / kRateF);
                const float q = 1.6f + 6.5f * (0.35f + 0.65f * std::fabs(warp));
                const float k = 1.f / q;
                const float a1 = 1.f / (1.f + g * (g + k));
                const float a2 = g * a1;
                const float a3 = g * a2;
                const float v3 = rawSig - fSrS2[c];
                const float v1 = a1 * fSrS1[c] + a2 * v3; // BP
                const float v2 = fSrS2[c] + a2 * fSrS1[c] + a3 * v3; // LP
                fSrS1[c] = softClip(2.f * v1 - fSrS1[c]); // analog saturation in SVF core!
                fSrS2[c] = softClip(2.f * v2 - fSrS2[c]);
                const float hp = rawSig - k * v1 - v2;

                // WARP CCW: LP -> BP; WARP CW: BP -> HP
                float filt = 0.f;
                if (warp <= 0.f) filt = v2 * (1.f - 0.65f * lpBpAmt) + v1 * (0.85f * lpBpAmt);
                else filt = v1 * (1.f - 0.60f * hpXorAmt) + hp * (0.75f * hpXorAmt) + v2 * 0.20f;
                outS[c] = softClip(filt * 0.92f);

                advance(c == 0 ? 0 : 2, inc1);
                advance(c == 0 ? 1 : 3, hz2 / kRateF);
            }
            l = outS[0];
            r = outS[1];
            break;
        }

        case 21: { // Algo 21 (3·6): Dual Drone (dual VCOs + Saw/Slide LFO + dual cascaded VCF)
            const float sawLfoAmt = std::clamp(-warp, 0.f, 1.f);
            const float slideDriveAmt = std::clamp(warp, 0.f, 1.f);

            // Hidden background sine PWM LFOs (fixed subtle movement)
            fDcPwmPh[0] += 0.43f / kRateF;
            if (fDcPwmPh[0] >= 1.f) fDcPwmPh[0] -= 1.f;
            fDcPwmPh[1] += 0.67f / kRateF;
            if (fDcPwmPh[1] >= 1.f) fDcPwmPh[1] -= 1.f;
            const float pwmMod0 = 0.08f * fastSin01(fDcPwmPh[0]);
            const float pwmMod1 = 0.08f * fastSin01(fDcPwmPh[1]);

            // Internal Clock -> Saw LFO (WARP CCW) or Alternating Slide LFO (WARP CW)
            float lfoCut = 0.f, lfoPitch = 0.f;
            const float absWarp = std::fabs(warp);
            if (absWarp > 0.01f) {
                float clkHz = 0.35f * std::pow(26.f, absWarp); // 0.35 .. 9.1 Hz
                if (genClocked) {
                    const int dIdx = rateSyncDivIndex(int(std::lround(absWarp * 127.f)));
                    clkHz = divHz(dIdx, tempoBpm);
                }
                fDcClkPh += clkHz / kRateF;
                if (fDcClkPh >= 1.f) {
                    fDcClkPh -= std::floor(fDcClkPh);
                    fDcSlideSign = -fDcSlideSign; // alternating polarity per cycle
                }
                if (warp < 0.f) {
                    // Sawtooth/ramp downward chop on dual filter
                    const float sawEnv = 1.f - fDcClkPh;
                    lfoCut = (sawEnv * 2.f - 1.f) * sawLfoAmt * 2.4f;
                } else {
                    // Alternating Slide LFO (slewed trapezoidal square -> pitch slide + filter)
                    const float target = fDcSlideSign * slideDriveAmt;
                    fDcSlideVal += (target - fDcSlideVal) * (1.f / (0.045f * kRateF));
                    lfoCut = fDcSlideVal * 2.0f;
                    lfoPitch = fDcSlideVal * 0.45f; // subtle rhythmic pitch slide
                }
            }

            // SPAN CCW: beating unison baritone wall; SPAN CW: smoothed power intervals (0, -12, -5, +7, +12 st)
            float tgtSemi2 = 0.f;
            if (span < 0.f) {
                tgtSemi2 = span * 0.45f;
            } else {
                static constexpr float kDcInt[5] = { 0.05f, -12.f, -5.f, 7.f, 12.f };
                tgtSemi2 = kDcInt[std::clamp(int(std::lround(span * 4.f)), 0, 4)];
            }
            fSemiSm[0] += (tgtSemi2 - fSemiSm[0]) * (1.f / (0.022f * kRateF));

            const float hz1 = std::clamp(hz * std::pow(2.f, lfoPitch / 12.f), 16.f, 12000.f);
            const float hz2 = std::clamp(hz1 * std::pow(2.f, fSemiSm[0] / 12.f), 16.f, 14000.f);
            const float inc1 = hz1 / kRateF;
            const float inc2L = hz2 / kRateF;
            const float inc2R = std::clamp(hz2 * (1.f + 0.004f + 0.008f * std::fabs(span)), 16.f, 14000.f) / kRateF;
            const float subInc = std::clamp(hz1 * 0.5f, 10.f, 8000.f) / kRateF;

            // SCAN: push-pull dual oscillator wave morph (dual sqr+sub -> sqr+saw -> dual saw -> pulse+sub)
            const float w1 = std::clamp(0.28f + 0.30f * scan + pwmMod0, 0.f, 0.85f);
            const float w2 = std::clamp(0.28f + 0.32f * std::min(scan * 1.4f, 1.f) - 0.28f * std::max(0.f, scan - 0.65f) + pwmMod1,
                                        0.f, 0.85f);
            const float subWt = 0.42f * (1.f - 0.5f * std::sin(kPi * scan)) + 0.25f * std::max(0.f, scan - 0.65f);

            const float o1 = tbl.sampleAnalog(fPh[0], inc1, w1);
            const float o2L = tbl.sampleAnalog(fPh[1], inc2L, w2);
            const float o2R = tbl.sampleAnalog(fPh[2], inc2R, w2);
            const float sub = tbl.sampleAnalog(fPh[3], subInc, 0.32f);
            advance(0, inc1);
            advance(1, inc2L);
            advance(2, inc2R);
            advance(3, subInc);

            const float drive = 1.25f + 1.85f * slideDriveAmt + 0.45f * morph;
            const float rawL = softClip((o1 * 0.65f + o2L * 0.60f + sub * subWt) * drive);
            const float rawR = softClip((o1 * 0.65f + o2R * 0.60f + sub * subWt) * drive);

            // Filter 1 (Raw gritty self-oscillating 2-pole) -> Filter 2 (Clean 4-pole LP)
            const float baseCut1 = 95.f * std::pow(80.f, morph); // 95 Hz .. 7600 Hz
            const float cut1 = std::clamp(baseCut1 * std::pow(2.f, lfoCut), 45.f, 0.38f * kRateF);
            const float g1 = std::tan(kPi * cut1 / kRateF);
            const float q1 = 1.4f + 5.8f * (0.25f + 0.75f * std::sin(kPi * std::min(morph * 1.1f, 0.95f))) + 2.2f * slideDriveAmt;
            const float k1 = 1.f / q1;
            const float a1 = 1.f / (1.f + g1 * (g1 + k1));
            const float a2 = g1 * a1;
            const float a3 = g1 * a2;

            const float cut2 = std::clamp(cut1 * 1.45f + 180.f, 80.f, 16000.f);
            const float lp2A = 1.f - std::exp(-kTwoPi * cut2 / kRateF);

            const float inPair[2] = { rawL, rawR };
            float outS[2];
            for (int c = 0; c < 2; ++c) {
                const float v3 = inPair[c] - fDcS2[c];
                const float v1 = a1 * fDcS1[c] + a2 * v3;
                const float v2 = fDcS2[c] + a2 * fDcS1[c] + a3 * v3;
                // Asymmetric discrete-transistor saturation inside Filter 1 core!
                const float s1n = 2.f * v1 - fDcS1[c];
                const float s2n = 2.f * v2 - fDcS2[c];
                fDcS1[c] = softClip(s1n + 0.12f * s1n * s1n);
                fDcS2[c] = softClip(s2n);

                // Clean 4-pole cascaded lowpass (Filter 2)
                float y = v2 * 0.85f + v1 * (0.18f * slideDriveAmt);
                for (int st = 0; st < 4; ++st) {
                    fDcLp[c][st] += (y - fDcLp[c][st]) * lp2A;
                    y = fDcLp[c][st];
                }
                outS[c] = softClip(y * (1.05f + 0.35f * slideDriveAmt));
            }
            l = outS[0];
            r = outS[1];
            break;
        }

        case 22: { // Algo 22 (3·7): Organismic (4-voice paired hyper-FM + power-rail pitch sag)
            const float sagAmt = std::clamp(-warp, 0.f, 1.f);
            const float totalFb = std::clamp(warp, 0.f, 1.f);

            // 4-voice tuning clusters across SCAN: unison -> dark minor -> fifths -> microtonal swarm
            static constexpr float kClust[4][4] = {
                { -0.14f, -0.04f, +0.05f, +0.16f }, // unison chorus
                { -12.f,   0.f,    3.f,    7.f   }, // dark minor
                { -12.f,   0.f,    7.f,   12.f   }, // cathedral fifths
                {  -5.3f,  0.f,    4.7f,  11.4f  }, // microtonal ritual swarm
            };
            const float cs = std::clamp(scan, 0.f, 1.f) * 3.f;
            const int c0 = std::min(int(cs), 2);
            const float cf = cs - float(c0);

            // Slow autonomous organismic drift
            fOrbitPh += (0.12f + 0.65f * sagAmt) / kRateF;
            if (fOrbitPh >= 1.f) fOrbitPh -= 1.f;

            // Analog power-rail pitch sag: heavy modulation energy pulls all 4 voices down slightly!
            const float modEnergy = 0.25f * (std::fabs(fPrev[0]) + std::fabs(fPrev[1]) +
                                             std::fabs(fPrev[2]) + std::fabs(fPrev[3]));
            fOrgSag += (modEnergy - fOrgSag) * (1.f / (0.040f * kRateF));
            const float sagSemi = -sagAmt * 1.85f * fOrgSag;

            // Paired hyper-FM depth: (0 <-> 1) and (2 <-> 3), plus cross-pair bleed at high MORPH/totalFb
            const float fmPair = 0.15f + 2.8f * morph * morph;
            const float crossBleed = (0.12f * morph + 0.65f * totalFb);
            const float width = 0.30f + 0.68f * std::fabs(span);
            static constexpr float kPanL[4] = { 0.88f, 0.65f, 0.35f, 0.12f };
            static constexpr float kPanR[4] = { 0.12f, 0.35f, 0.65f, 0.88f };

            float sumL = 0.f, sumR = 0.f;
            float cur[4];
            for (int i = 0; i < 4; ++i) {
                const float tgt = kClust[c0][i] + (kClust[c0 + 1][i] - kClust[c0][i]) * cf;
                fSemiSm[i] += (tgt - fSemiSm[i]) * (1.f / (0.024f * kRateF));
                const float pairOff = (i >= 2 ? span * 0.65f : -span * 0.35f);
                const float drift = sagAmt * 0.22f * fastSin01(fOrbitPh + float(i) * 0.23f);

                const int mate = i ^ 1;
                const int opp = (i + 2) & 3;
                const float fmSig = fPrev[mate] * fmPair + fPrev[opp] * crossBleed;
                const float oHz = std::clamp(hz * std::pow(2.f, (fSemiSm[i] + pairOff + drift + sagSemi) / 12.f) *
                                             std::pow(2.f, std::clamp(fmSig, -2.5f, 2.5f)), 14.f, 16000.f);
                const float inc = oHz / kRateF;
                // Warm nonlinear triangle-to-saturated-saw core
                const float tri = (fPh[i] < 0.5f) ? (4.f * fPh[i] - 1.f) : (3.f - 4.f * fPh[i]);
                const float s = softClip(tri * (1.15f + 1.6f * morph + 1.4f * totalFb) + 0.25f * fPrev[mate] * totalFb);
                cur[i] = s;
                const float pL = 0.5f + (kPanL[i] - 0.5f) * width;
                const float pR = 0.5f + (kPanR[i] - 0.5f) * width;
                sumL += s * pL;
                sumR += s * pR;
                advance(i, inc);
            }
            for (int i = 0; i < 4; ++i) fPrev[i] = cur[i];
            l = softClip(sumL * (0.48f + 0.25f * totalFb));
            r = softClip(sumR * (0.48f + 0.25f * totalFb));
            break;
        }

        default: { // Algo 23 (3·8): Bytebeat CMOS (4040/XOR + pitch-tracked Bytebeat fractal logic)
            const float smoothAmt = std::clamp(-warp, 0.f, 1.f);
            const float gritAmt = std::clamp(warp, 0.f, 1.f);

            // Pitch-tracked integer counter: 32 ticks per fundamental cycle tracks BASIS cleanly!
            const float tickHzL = std::clamp(hz * 32.f, 256.f, 44000.f);
            const float ratioR = (span < 0.f) ? (1.f + 0.002f * (-span))
                                              : (1.f + 0.004f + 0.25f * span * span);
            const float tickHzR = std::clamp(tickHzL * ratioR, 256.f, 44000.f);

            const uint32_t shA = uint32_t(1 + int(morph * 6.f));
            const uint32_t shB = uint32_t(2 + int((1.f - morph) * 5.f + std::fabs(span) * 3.f));
            const uint32_t mask = 0xFFu;
            const int formula = std::clamp(int(std::floor(scan * 3.99f)), 0, 3);

            auto evalByte = [&](uint32_t t, uint32_t chOff) -> float {
                const uint32_t tt = t + chOff;
                uint32_t v = 0;
                switch (formula) {
                case 0: // 4040 CMOS ripple-counter XOR harmonics
                    v = ((tt << 3) ^ (tt << (shA & 3u))) ^ ((tt >> shB) * 19u);
                    break;
                case 1: // Sierpinski fractal harmonic logic
                    v = ((tt * 8u) & (tt >> shA)) ^ (tt << 2);
                    break;
                case 2: // Polyrhythmic Bytebeat arpeggio/fractal
                    v = (tt * (((tt >> (shA + 3u)) | (tt >> (shB + 4u))) & 15u)) ^ (tt << 3);
                    break;
                default: // Chaotic CMOS logic ring
                    v = (((tt << 3) ^ (tt >> shA)) * ((tt >> (shB + 2u)) | 3u)) ^ (tt >> 1);
                    break;
                }
                const float raw = (float(v & mask) / 127.5f) - 1.f;
                return raw;
            };

            const float ticks[2] = { tickHzL, tickHzR };
            // WARP CCW smooths harsh CMOS into Boards-of-Canada lo-fi pads; CW preserves raw bit grit
            const float lpAlpha = std::clamp(0.85f * (1.f - 0.92f * smoothAmt) + 0.03f, 0.03f, 0.95f);

            float outS[2];
            for (int c = 0; c < 2; ++c) {
                const float jit = gritAmt > 0.01f ? (1.f + 0.08f * gritAmt * (nextRand01() * 2.f - 1.f)) : 1.f;
                fPh[c] += (ticks[c] * jit) / kRateF;
                while (fPh[c] >= 1.f) {
                    fPh[c] -= 1.f;
                    ++fByteT[c];
                    const uint32_t chOff = (c == 1 && span > 0.f) ? uint32_t(span * 64.f) : 0u;
                    fByteVal[c] = evalByte(fByteT[c], chOff);
                }
                float s = fByteVal[c];
                // Subtle sub-octave CMOS square reinforcement when SPAN CCW
                if (span < -0.05f) {
                    const float subBit = ((fByteT[c] >> 5) & 1u) ? 1.f : -1.f;
                    s = s * (1.f - 0.35f * (-span)) + subBit * (0.45f * (-span));
                }
                // Analog LP de-harshing + DC block
                fByteLp[c] += (s - fByteLp[c]) * lpAlpha;
                const float dc = fByteLp[c] - fChaosDcX[c] + 0.995f * fChaosDcY[c];
                fChaosDcX[c] = fByteLp[c];
                fChaosDcY[c] = dc;
                float out = dc;
                if (gritAmt > 0.01f) {
                    // Hard 2-bit/comparator edge grit
                    const float q = std::round(out * (6.f - 4.f * gritAmt)) / (6.f - 4.f * gritAmt);
                    out = out * (1.f - 0.65f * gritAmt) + q * (0.75f * gritAmt);
                }
                outS[c] = softClip(out * 0.88f);
            }
            l = outS[0];
            r = outS[1];
            break;
        }
        }

        outL = l * fFade;
        outR = r * fFade;
    }

private:
    void advance(int i, float inc)
    {
        fPh[i] += inc;
        if (fPh[i] >= 1.f) fPh[i] -= std::floor(fPh[i]);
    }

    void advanceSigned(int i, float inc)
    {
        fPh[i] += inc;
        fPh[i] -= std::floor(fPh[i]);
    }

    float nextRand01()
    {
        fRng = fRng * 1664525u + 1013904223u;
        return float((fRng >> 8) & 0xFFFFFFu) / 16777216.f;
    }

    float nextPink()
    {
        const float w = nextRand01() * 2.f - 1.f;
        fPink[0] = 0.99765f * fPink[0] + w * 0.0990460f;
        fPink[1] = 0.96300f * fPink[1] + w * 0.2965164f;
        fPink[2] = 0.57000f * fPink[2] + w * 1.0526913f;
        return (fPink[0] + fPink[1] + fPink[2] + w * 0.1848f) * 0.24f;
    }

    void writeStr(int c, float v)
    {
        fStrBuf[size_t(c) * kStrMax + size_t(fStrWrite[c])] = v;
        fStrWrite[c] = (fStrWrite[c] + 1) & kStrMask;
    }

    float readStr(int c, float delaySamples) const
    {
        const float* buf = fStrBuf.data() + size_t(c) * kStrMax;
        float pos = float(fStrWrite[c]) - delaySamples;
        while (pos < 0.f) pos += float(kStrMax);
        const int i0 = int(pos) & kStrMask;
        const int i1 = (i0 + 1) & kStrMask;
        const float frac = pos - std::floor(pos);
        return buf[i0] + (buf[i1] - buf[i0]) * frac;
    }

    static float fastSin01(float ph01)
    {
        struct SineLut {
            float t[513];
            SineLut()
            {
                for (int i = 0; i <= 512; ++i) t[i] = std::sin(kTwoPi * float(i) / 512.f);
            }
        };
        static const SineLut lut;
        float p = ph01 - std::floor(ph01);
        const float x = p * 512.f;
        const int i = int(x) & 511;
        return lut.t[i] + (lut.t[i + 1] - lut.t[i]) * (x - float(int(x)));
    }

    static float fastCos01(float ph01) { return fastSin01(ph01 + 0.25f); }

    static constexpr int kGenMaxPts = 12;

    void resetScanned()
    {
        for (int i = 0; i < 64; ++i) {
            fScanPos[i] = 0.65f * std::sin(kTwoPi * float(i) / 64.f) + 0.25f * std::sin(kTwoPi * 3.f * float(i) / 64.f);
            fScanVel[i] = 0.f;
        }
        fScanTick = 0;
        fScanStrikeCnt = 0;
        fScanStrikePos = 16;
        fScanNorm = 1.f;
    }

    void resetStochWalk()
    {
        for (int c = 0; c < 2; ++c) {
            fGenCurPts[c] = 8;
            for (int k = 0; k < kGenMaxPts; ++k) {
                fGenAmp[c][k] = 0.75f * std::sin(kTwoPi * float(k) / 8.f + float(c) * 0.4f);
                fGenDt[c][k] = 1.f;
                fGenT[c][k] = float(k) / 8.f;
            }
            fGenT[c][8] = 1.f;
            fGenT[c][kGenMaxPts] = 1.f;
        }
        fChaosDcX[0] = fChaosDcX[1] = fChaosDcY[0] = fChaosDcY[1] = 0.f;
    }

    void resetBank3Hw(uint32_t seed)
    {
        fSrReg[0] = uint8_t((seed ^ 0xA5u) & 0xFFu);
        fSrReg[1] = uint8_t((seed ^ 0x5Au) & 0xFFu);
        if (fSrReg[0] == 0) fSrReg[0] = 0xA5u;
        if (fSrReg[1] == 0) fSrReg[1] = 0x5Au;
        for (int c = 0; c < 2; ++c) {
            fSrRaw[c] = fSrCv[c] = 0.f;
            fSrClkPh[c] = 0.f;
            fSrS1[c] = fSrS2[c] = 0.f;
            fDcPwmPh[c] = float(c) * 0.33f;
            fDcS1[c] = fDcS2[c] = 0.f;
            for (int st = 0; st < 4; ++st) fDcLp[c][st] = 0.f;
            fByteT[c] = (seed * 131u + uint32_t(c) * 37u) & 0xFFFFu;
            fByteVal[c] = fByteLp[c] = 0.f;
        }
        fDcClkPh = 0.f;
        fDcSlideSign = 1.f;
        fDcSlideVal = 0.f;
        fOrgSag = 0.f;
    }

    uint32_t fRng = 0x9E3779B9u;
    float fPh[4] = {};
    float fPrev[4] = {};
    float fSemiSm[4] = {};
    float fSwarmPh[7] = {};
    float fAddPh[16] = {};
    float fAddInc[16] = {};
    float fAddAmpL[16] = {};
    float fAddAmpR[16] = {};
    int fAddTick = 0;
    float fOrbitPh = 0.f;
    int fCurAlgo = -1;
    float fFade = 1.f;

    // Bowed String waveguide state
    std::vector<float> fStrBuf;
    int fStrWrite[2] = {};
    float fStrLp[2] = {};
    float fStrDcX[2] = {}, fStrDcY[2] = {};
    float fStrDelaySm[2] = { 360.f, 360.f };
    float fStrSemiSm = 0.f;

    // Modal Resonator 6x2 TPT SVF state
    int fModTick = 0;
    float fModS1[2][6] = {}, fModS2[2][6] = {};
    float fModG[2][6] = {}, fModK[2][6] = {};
    float fModA1[2][6] = {}, fModA2[2][6] = {}, fModA3[2][6] = {};
    float fModAmp[2][6] = {};

    // Pulsar Cloud per-grain stochastic state
    float fGrainJit[2] = {};
    float fGrainAmp[2] = { 1.f, 1.f };

    // Chaos Attractor dual stereo Rössler state
    float fCx[2] = { 0.6f, -0.5f };
    float fCy[2] = { 0.1f, 0.25f };
    float fCz[2] = { 0.05f, 0.08f };
    float fChaosDcX[2] = {}, fChaosDcY[2] = {};

    // Aero Noise 4x TPT SVF & colored noise state
    int fAeroTick = 0;
    float fAeroS1[4] = {}, fAeroS2[4] = {};
    float fAeroG[4] = {}, fAeroK[4] = {};
    float fAeroA1[4] = {}, fAeroA2[4] = {}, fAeroA3[4] = {};
    float fPink[3] = {};
    float fBrown = 0.f;
    float fGust = 0.f;

    // Bank 3 XENOS state: Scanned Synthesis (64-mass ring), Stochastic Walk breakpoints, Feedback Loop tap
    float fScanPos[64] = {}, fScanVel[64] = {};
    int fScanTick = 0, fScanStrikeCnt = 0, fScanStrikePos = 16;
    float fScanNorm = 1.f;

    float fGenAmp[2][kGenMaxPts] = {};
    float fGenDt[2][kGenMaxPts] = {};
    float fGenT[2][kGenMaxPts + 1] = {};
    int fGenCurPts[2] = { 8, 8 };

    float fFbLast[2] = {};

    // Bank 3 algos (Shift-Reg Chaos, Dual Drone, Organismic, Bytebeat CMOS)
    uint8_t fSrReg[2] = { 0xA5u, 0x5Au };
    float fSrRaw[2] = {}, fSrCv[2] = {}, fSrClkPh[2] = {};
    float fSrS1[2] = {}, fSrS2[2] = {};
    float fDcPwmPh[2] = {}, fDcClkPh = 0.f, fDcSlideSign = 1.f, fDcSlideVal = 0.f;
    float fDcS1[2] = {}, fDcS2[2] = {}, fDcLp[2][4] = {};
    float fOrgSag = 0.f;
    uint32_t fByteT[2] = {};
    float fByteVal[2] = {}, fByteLp[2] = {};
};

} // namespace maquina::aether
