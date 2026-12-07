// AetherMod.hpp - AR gate envelope (MODE: GATE/DRONE), stereo envelope follower (FX),
// 4-waveform Mod LFO, Shift-Register chaos modulator (Free/Clock), 3D Strange
// Attractor (Fast/Slow/Glacial/Eon, X/Y/Z), Wander stepped/smooth/jitter generator
// (Free/Clock + Cluster), cascading CV normalling router, and 4-slot
// Source/Destination/Amount/Offset Modulation Routing Matrix.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "AetherUnits.hpp"

namespace maquina::aether {

enum class ModNorm : uint8_t {
    Cascade = 0, AllLfo = 1, AllEnv = 2, Split = 3,
    AllShift = 4, AllAttract = 5, AllWander = 6, ChaosMix = 7
};

enum class LfoWave : uint8_t { Sine = 0, Triangle = 1, Drift = 2, Chaos = 3 };
enum class AttrSpeed : uint8_t { Fast = 0, Slow = 1, Glacial = 2, Eon = 3 };

// Synth Routing Matrix Sources (14 entries; keep in sync with tools/gen_params.py)
enum class ModSrc : uint8_t {
    Off = 0, Lfo = 1, Env = 2, ShiftReg = 3, ShiftGate = 4,
    AttrX = 5, AttrY = 6, AttrZ = 7,
    WndStep = 8, WndSmooth = 9, WndJitter = 10,
    AtMod = 11, Velocity = 12, KeyTrack = 13,
    Count = 14
};

// Synth Routing Matrix Destinations (22 entries; keep in sync with tools/gen_params.py)
enum class ModDst : uint8_t {
    Off = 0, Morph = 1, Warp = 2, Span = 3, Scan = 4, Fuse = 5,
    Basis = 6, Field = 7, Time = 8, Form = 9, Cell = 10, Feed = 11,
    Mix = 12, ShmMix = 13,
    ShiftRate = 14, ShiftChaos = 15, AttrBal = 16, WndRate = 17,
    Level = 18, LfoRate = 19, ShmDecay = 20, ShmTone = 21,
    Count = 22
};

struct ModSlot {
    uint8_t src = 0; // ModSrc
    uint8_t dst = 0; // ModDst
    float amt = 0.f; // bipolar -1..+1
    float off = 0.f; // bipolar -1..+1
};

// ---------------------------------------------------------------------------
// Shift-register chaos modulation unit (8-bit shift register + XOR + 3-bit R-2R DAC)

class ShiftRegUnit {
public:
    void reset(uint32_t seed)
    {
        fReg = uint8_t((seed ^ 0xA5u) & 0xFFu);
        if (fReg == 0) fReg = 0xA5u;
        fClkPh = 0.f;
        fDataPh = 0.27f;
        fDacRaw = 0.f;
        fDacOut = 0.f;
        fGateOut = 1.f;
        fRng = seed ? (seed * 2654435761u + 1u) : 0x5EED1234u;
    }

    // Step at block rate (blockFrames <= 32).
    // clocked=false: free dual-osc self-FM chaos; clocked=true: locked to rateHz (BPM div).
    void stepBlock(float rateHz, bool clocked, float chaos, float slew, int blockFrames)
    {
        const float dt = float(blockFrames) / kRateF;
        const float ch = std::clamp(chaos, 0.f, 1.f);

        // In Unclocked mode, shift-register CV cross-modulates clock & data oscillators
        const float selfFm = clocked ? 0.f : (ch * 1.45f * fDacRaw);
        const float effClkHz = std::clamp(rateHz * std::pow(2.f, selfFm), 0.04f, 60.f);
        // Data oscillator runs at irrational golden-ratio multiple so bit stream stays rich
        const float dataHz = std::clamp(rateHz * (1.618034f + 0.55f * ch) * std::pow(2.f, -0.8f * selfFm),
                                        0.06f, 120.f);

        fDataPh += dataHz * dt;
        if (fDataPh >= 1.f) fDataPh -= std::floor(fDataPh);

        fClkPh += effClkHz * dt;
        if (fClkPh >= 1.f) {
            fClkPh -= std::floor(fClkPh);
            const uint8_t bit7 = (fReg >> 7) & 1u;
            const uint8_t dataBit = (fDataPh < 0.5f) ? 1u : 0u;
            uint8_t newBit = bit7; // chaos=0: pure locked repeating 8-bit loop!
            if (ch > 0.01f) {
                // Probability of XOR mutation scales smoothly from locked loop (0) to full XOR + noise (1)
                const uint8_t xorBit = dataBit ^ bit7;
                fRng = fRng * 1664525u + 1013904223u;
                const float r = float((fRng >> 8) & 0xFFFFu) / 65536.f;
                if (r < ch) newBit = xorBit;
                if (ch > 0.72f) {
                    fRng = fRng * 1664525u + 1013904223u;
                    const float r2 = float((fRng >> 8) & 0xFFFFu) / 65536.f;
                    if (r2 < (ch - 0.72f) * 1.4f) newBit ^= 1u;
                }
            }
            fReg = uint8_t(((fReg << 1) | newBit) & 0xFFu);
            if (fReg == 0) fReg = 0x01u; // anti-lockup guard

            // 3-bit weighted R-2R DAC from top 3 shift-register bits (5, 6, 7) -> [-1, +1]
            const int dac3 = ((fReg >> 5) & 1) + (((fReg >> 6) & 1) << 1) + (((fReg >> 7) & 1) << 2);
            fDacRaw = (float(dac3) / 3.5f) - 1.f;
            fGateOut = (fReg & 0x80u) ? 1.f : -1.f;
        }

        // Slew: 0 = crisp 8-step R-2R stairs (1 ms anti-click), 1 = smooth liquid contour
        const float sl = std::clamp(slew, 0.f, 1.f);
        const float tau = 0.0012f + 0.35f * sl * sl;
        const float alpha = 1.f - std::exp(-dt / tau);
        fDacOut += (fDacRaw - fDacOut) * alpha;
    }

    float cv() const { return fDacOut; }
    float gate() const { return fGateOut; }

private:
    uint8_t fReg = 0xA5u;
    uint32_t fRng = 0x5EED1234u;
    float fClkPh = 0.f;
    float fDataPh = 0.27f;
    float fDacRaw = 0.f;
    float fDacOut = 0.f;
    float fGateOut = 1.f;
};

// ---------------------------------------------------------------------------
// Double-scroll strange attractor modulation unit (3D chaotic ODE, X/Y/Z outputs)

class AttractorUnit {
public:
    void reset(uint32_t seed)
    {
        const float s = float((seed * 2654435761u) & 0xFFu) / 255.f;
        fX = 0.45f + 0.35f * (s - 0.5f);
        fY = -0.35f;
        fZ = 0.20f;
    }

    void stepBlock(AttrSpeed speed, float balance, int blockFrames)
    {
        // Attractor speed scales: Fast (~6s), Slow (~20s), Glacial (~75s), Eon (~25m)
        static constexpr float kRateScale[4] = { 1.35f, 0.38f, 0.11f, 0.006f };
        const float dt = (float(blockFrames) / kRateF) * kRateScale[std::clamp(int(speed), 0, 3)];
        const float bias = std::clamp(balance, -1.f, 1.f) * 0.28f;

        // Bounded 3D double-scroll chaotic ODE (Chua/Lorenz-like two-well hopping, RK2)
        auto deriv = [&](float x, float y, float z, float& dx, float& dy, float& dz) {
            const float nl = 1.35f * x - 0.55f * x * x * x; // double-well restoring force
            dx = 2.2f * (y - x + nl) + bias;
            dy = x - 0.85f * y + z;
            dz = -1.95f * y - 0.08f * z;
        };

        float dx1, dy1, dz1, dx2, dy2, dz2;
        deriv(fX, fY, fZ, dx1, dy1, dz1);
        const float xm = fX + 0.5f * dt * dx1;
        const float ym = fY + 0.5f * dt * dy1;
        const float zm = fZ + 0.5f * dt * dz1;
        deriv(xm, ym, zm, dx2, dy2, dz2);

        fX += dt * dx2;
        fY += dt * dy2;
        fZ += dt * dz2;

        // Hard safety guard (avoid std::isfinite under -ffast-math)
        if (!(fX >= -6.f && fX <= 6.f) || !(fY >= -6.f && fY <= 6.f) || !(fZ >= -6.f && fZ <= 6.f)) {
            fX = 0.45f; fY = -0.35f; fZ = 0.20f;
        }
    }

    float x() const { return std::clamp(fX * 0.58f, -1.f, 1.f); }
    float y() const { return std::clamp(fY * 0.65f, -1.f, 1.f); }
    float z() const { return std::clamp((-fY + 0.45f * fZ) * 0.55f, -1.f, 1.f); }

private:
    float fX = 0.45f, fY = -0.35f, fZ = 0.20f;
};

// ---------------------------------------------------------------------------
// Wander random modulation unit
// (Stepped S&H + Vactrol Smooth + 2nd-order chasing Jitter CV with step clustering)

class WanderUnit {
public:
    void reset(uint32_t seed)
    {
        fRng = seed ? (seed * 747796405u + 2891336453u) : 0xB0661Eu;
        fClkPh = 0.f;
        fStep = 0.25f;
        fSmooth = 0.25f;
        fJit = 0.25f;
        fJitVel = 0.f;
    }

    void stepBlock(float rateHz, float cluster, float jitterLag, int blockFrames)
    {
        const float dt = float(blockFrames) / kRateF;
        const float hz = std::clamp(rateHz, 0.05f, 40.f);
        const float scatter = std::clamp(cluster, 0.f, 1.f);
        const float lag = std::clamp(jitterLag, 0.f, 1.f);

        fClkPh += hz * dt;
        if (fClkPh >= 1.f) {
            fClkPh -= std::floor(fClkPh);
            const float rawRand = nextRandBipolar();
            // Step clustering: low values cluster tightly around previous voltage; high = full scatter
            const float clusterStep = std::clamp(fStep + rawRand * (0.18f + 0.45f * scatter), -1.f, 1.f);
            const float fullVal = rawRand;
            fStep = std::clamp(clusterStep * (1.f - scatter * scatter) + fullVal * (scatter * scatter), -1.f, 1.f);
            // Gentle kick to jitter velocity on clock edge for organic overshoot
            fJitVel += (fStep - fJit) * (2.5f + 4.5f * (1.f - lag));
        }

        // Smooth CV: asymmetric LP tracking Stepped
        const float smTau = std::clamp((0.06f + 0.55f * lag) / std::max(0.35f, std::sqrt(hz)), 0.008f, 1.5f);
        const float smAlpha = 1.f - std::exp(-dt / smTau);
        fSmooth += (fStep - fSmooth) * smAlpha;

        // Jitter CV: underdamped 2nd-order chasing circuit (sinusoidal overshoot/quiver toward Stepped)
        const float omega = kTwoPi * std::clamp(hz * (1.8f + 3.2f * (1.f - lag)), 0.6f, 38.f);
        const float zeta = 0.19f + 0.24f * lag; // lightly damped -> decaying sinusoidal quiver
        const float acc = omega * omega * (fStep - fJit) - 2.f * zeta * omega * fJitVel;
        fJitVel = std::clamp(fJitVel + acc * dt, -35.f, 35.f);
        fJit = std::clamp(fJit + fJitVel * dt, -1.f, 1.f);
    }

    float stepped() const { return fStep; }
    float smooth() const { return fSmooth; }
    float jitter() const { return fJit; }

private:
    float nextRandBipolar()
    {
        fRng = fRng * 1664525u + 1013904223u;
        return (float((fRng >> 8) & 0xFFFFu) / 32767.5f) - 1.f;
    }

    uint32_t fRng = 0xB0661Eu;
    float fClkPh = 0.f;
    float fStep = 0.25f;
    float fSmooth = 0.25f;
    float fJit = 0.25f;
    float fJitVel = 0.f;
};

// ---------------------------------------------------------------------------
// Unified Modulation Engine (LFO + Env + Shift Reg + Attractor + Wander + Matrix)

class AetherMod {
public:
    void reset(uint32_t seed)
    {
        fRng = seed ? seed : 0xA37E51u;
        fEnv = 0.f;
        fEnvFollow = 0.f;
        fLfoPh = 0.f;
        fDriftCur = 0.f;
        fDriftTarget = 0.f;
        fChaosX = 0.17f;
        fChaosY = -0.31f;
        fChaosZ = 0.53f;
        fShift.reset(seed);
        fAttr.reset(seed);
        fWander.reset(seed);
        for (int i = 0; i < 4; ++i) fCrossFb[i] = 0.f;
    }

    // Step block-rate LFO
    float stepLfoBlock(float rateHz, LfoWave wave, int blockFrames)
    {
        const float dt = float(blockFrames) / kRateF;
        const float hz = std::clamp(rateHz, 0.01f, 25.f);
        const float prevPh = fLfoPh;
        fLfoPh += hz * dt;
        const bool wrapped = fLfoPh >= 1.f;
        if (wrapped) fLfoPh -= std::floor(fLfoPh);

        switch (wave) {
        case LfoWave::Sine:
            return std::sin(kTwoPi * fLfoPh);
        case LfoWave::Triangle:
            return fLfoPh < 0.5f ? (4.f * fLfoPh - 1.f) : (3.f - 4.f * fLfoPh);
        case LfoWave::Drift: {
            if (wrapped || prevPh == 0.f) fDriftTarget = nextRandBipolar();
            const float slew = std::clamp(hz * dt * 2.5f, 0.001f, 0.45f);
            fDriftCur += (fDriftTarget - fDriftCur) * slew;
            return fDriftCur;
        }
        case LfoWave::Chaos:
        default: {
            const float step = std::clamp(hz * dt * 0.45f, 0.0005f, 0.035f);
            const float dx = 10.f * (fChaosY - fChaosX);
            const float dy = fChaosX * (28.f - fChaosZ) - fChaosY;
            const float dz = fChaosX * fChaosY - (8.f / 3.f) * fChaosZ;
            fChaosX = std::clamp(fChaosX + dx * step, -25.f, 25.f);
            fChaosY = std::clamp(fChaosY + dy * step, -25.f, 25.f);
            fChaosZ = std::clamp(fChaosZ + dz * step, 0.f, 55.f);
            return std::clamp(fChaosX / 18.f, -1.f, 1.f);
        }
        }
    }

    // Step block-rate Chaos Modulators (Shift Reg, Attractor, Wander) with cross-mod feedback
    void stepChaosBlock(float shiftRateHz, bool shiftClocked, float shiftChaos, float shiftSlew,
                        AttrSpeed attrSpeed, float attrBal,
                        float wndRateHz, float wndCluster, float wndLag,
                        bool runShift, bool runAttr, bool runWnd, int blockFrames)
    {
        // fCrossFb: [0]=ShiftRate, [1]=ShiftChaos, [2]=AttrBal, [3]=WndRate
        if (runShift) {
            const float effRate = std::clamp(shiftRateHz * std::pow(2.f, fCrossFb[0] * 2.5f), 0.04f, 60.f);
            const float effChaos = std::clamp(shiftChaos + fCrossFb[1] * 0.85f, 0.f, 1.f);
            fShift.stepBlock(effRate, shiftClocked, effChaos, shiftSlew, blockFrames);
        }
        if (runAttr) {
            const float effBal = std::clamp(attrBal + fCrossFb[2] * 0.85f, -1.f, 1.f);
            fAttr.stepBlock(attrSpeed, effBal, blockFrames);
        }
        if (runWnd) {
            const float effWndRate = std::clamp(wndRateHz * std::pow(2.f, fCrossFb[3] * 2.5f), 0.05f, 40.f);
            fWander.stepBlock(effWndRate, wndCluster, wndLag, blockFrames);
        }
    }

    // Per-sample AR gate envelope (with smooth DRONE override)
    float stepGateEnvSample(bool gate, bool drone, float attackSec, float releaseSec, float velocityGain)
    {
        const float target = drone ? 1.f : (gate ? velocityGain : 0.f);
        const float timeSec = (target > fEnv) ? std::max(attackSec, 0.001f) : std::max(releaseSec, 0.005f);
        const float coeff = 1.f - std::exp(-4.6f / (timeSec * kRateF));
        fEnv += (target - fEnv) * coeff;
        if (fEnv < 1e-6f && target == 0.f) fEnv = 0.f;
        return fEnv;
    }

    // Block-rate envelope follower for Aether FX
    float stepEnvFollowerBlock(const float* inL, const float* inR, int n, float sens)
    {
        float peak = 0.f;
        for (int i = 0; i < n; ++i) {
            const float m = std::max(std::fabs(inL[i]), std::fabs(inR[i]));
            if (m > peak) peak = m;
        }
        const float scaled = std::clamp(peak * (0.5f + 4.5f * std::clamp(sens, 0.f, 1.f)), 0.f, 1.f);
        const float alpha = (scaled > fEnvFollow) ? 0.35f : 0.045f;
        fEnvFollow += (scaled - fEnvFollow) * alpha;
        return fEnvFollow;
    }

    // Cascading CV normalling router (5 quick panel attenuverters)
    void routeQuick(ModNorm norm, float envSrc, float lfoSrc, float lfoDepth, float envDepth,
                    float perfMod, const float atten[5], float outDest[5],
                    bool shiftOn = true, bool attrOn = true, bool wndOn = true) const
    {
        const float srcA = envSrc * envDepth;
        const float srcB = lfoSrc * lfoDepth + perfMod;
        const bool lfoActive = (std::fabs(lfoDepth) > 0.005f) || (std::fabs(perfMod) > 0.005f);
        const float shf = shiftOn ? fShift.cv() : 0.f;
        const float att = attrOn ? fAttr.x() : 0.f;
        const float wnd = wndOn ? fWander.jitter() : 0.f;

        for (int i = 0; i < 5; ++i) {
            float sig = 0.f;
            switch (norm) {
            case ModNorm::Cascade:
                sig = (i == 0 || !lfoActive) ? srcA : srcB;
                break;
            case ModNorm::AllLfo:
                sig = srcB;
                break;
            case ModNorm::AllEnv:
                sig = srcA;
                break;
            case ModNorm::Split:
                sig = (i == 0 || i == 2) ? srcA : srcB;
                break;
            case ModNorm::AllShift:
                sig = shf;
                break;
            case ModNorm::AllAttract:
                sig = att;
                break;
            case ModNorm::AllWander:
                sig = wnd;
                break;
            case ModNorm::ChaosMix:
            default: {
                const float mixSrc[5] = { srcA, shf, att, wnd, srcB };
                sig = mixSrc[i];
                break;
            }
            }
            outDest[i] = std::clamp(sig * atten[i], -1.f, 1.f);
        }
    }

    // 4-slot Source / Destination / Amount / Offset Routing Matrix (Synth)
    // Populates dstAccum[0..ModDst::Count-1] and updates next-block modulator cross-mod feedback.
    void routeMatrix(const ModSlot slots[4], float lfoVal, float envVal, float perfMod,
                     float velocity, float keyTrackNorm, float dstAccum[int(ModDst::Count)],
                     bool shiftOn = true, bool attrOn = true, bool wndOn = true)
    {
        for (int d = 0; d < int(ModDst::Count); ++d) dstAccum[d] = 0.f;

        const float srcTable[int(ModSrc::Count)] = {
            0.f,                                          // Off
            lfoVal,                                       // LFO
            envVal,                                       // Env
            shiftOn ? fShift.cv() : 0.f,                  // Shift Reg
            shiftOn ? fShift.gate() : 0.f,                // Shift Gate
            attrOn ? fAttr.x() : 0.f,                     // Attr X
            attrOn ? fAttr.y() : 0.f,                     // Attr Y
            attrOn ? fAttr.z() : 0.f,                     // Attr Z
            wndOn ? fWander.stepped() : 0.f,              // Wnd Step
            wndOn ? fWander.smooth() : 0.f,               // Wnd Smooth
            wndOn ? fWander.jitter() : 0.f,               // Wnd Jitter
            perfMod,                                      // AT / Mod
            velocity,                                     // Velocity
            keyTrackNorm,                                 // KeyTrack
        };

        for (int s = 0; s < 4; ++s) {
            const int dst = int(slots[s].dst);
            const int src = int(slots[s].src);
            if (dst <= 0 || dst >= int(ModDst::Count)) continue;
            if (src <= 0 && std::fabs(slots[s].off) < 1e-4f) continue;
            const float sv = (src > 0 && src < int(ModSrc::Count)) ? srcTable[src] : 0.f;
            const float contrib = std::clamp(sv * slots[s].amt + slots[s].off, -1.f, 1.f);
            dstAccum[dst] = std::clamp(dstAccum[dst] + contrib, -1.f, 1.f);
        }

        // Latch cross-modulation destinations for next block
        fCrossFb[0] = dstAccum[int(ModDst::ShiftRate)];
        fCrossFb[1] = dstAccum[int(ModDst::ShiftChaos)];
        fCrossFb[2] = dstAccum[int(ModDst::AttrBal)];
        fCrossFb[3] = dstAccum[int(ModDst::WndRate)];
    }

    float currentEnv() const { return fEnv; }
    const ShiftRegUnit& shiftReg() const { return fShift; }
    const AttractorUnit& attractor() const { return fAttr; }
    const WanderUnit& wander() const { return fWander; }

private:
    float nextRandBipolar()
    {
        fRng = fRng * 1664525u + 1013904223u;
        return (float((fRng >> 8) & 0xFFFFu) / 32767.5f) - 1.f;
    }

    uint32_t fRng = 0xA37E51u;
    float fEnv = 0.f;
    float fEnvFollow = 0.f;
    float fLfoPh = 0.f;
    float fDriftCur = 0.f, fDriftTarget = 0.f;
    float fChaosX = 0.17f, fChaosY = -0.31f, fChaosZ = 0.53f;

    ShiftRegUnit fShift;
    AttractorUnit fAttr;
    WanderUnit fWander;
    float fCrossFb[4] = {};
};

} // namespace maquina::aether
