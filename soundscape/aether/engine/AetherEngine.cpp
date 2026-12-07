// AetherEngine.cpp - Maquina Aether & Maquina Aether FX DSP implementation.
// SPDX-License-Identifier: GPL-3.0-only
#include "AetherEngine.hpp"

#include <algorithm>
#include <cmath>

namespace maquina::aether {

Engine::Engine(uint32_t seed, bool isFx) : fSeed(seed ? seed : 1u), fIsFx(isFx)
{
    fParams.isFx = isFx;
    reset();
}

void Engine::reset()
{
    fGen.reset(fSeed);
    fFilter.reset();
    fProcessor.reset();
    fShimmer.reset();
    fMod.reset(fSeed);
    fTargetNote = 48.f;
    fGlideNote = 48.f;
    fVelGain = 1.f;
    fGate = false;
    fBendSemi = 0.f;
    fModWheel = 0.f;
    fAftertouch = 0.f;
    fLfoRateFb = 0.f;
    fSmInit = false;
}

void Engine::setNote(float midiNote, float velocity, bool gate)
{
    if (gate) {
        if (!fGate && fParams.glideSec <= 0.001f) fGlideNote = midiNote;
        fTargetNote = midiNote;
        const float v = std::clamp(velocity, 0.f, 1.f);
        fVelGain = (1.f - fParams.velocityAmt) + fParams.velocityAmt * v;
    }
    fGate = gate;
}

void Engine::render(const float* inL, const float* inR, float* outL, float* outR, int n)
{
    if (n <= 0) return;
    const Params& p = fParams;

    if (!fSmInit) {
        fSmMorph = p.morph;
        fSmWarp = p.warp;
        fSmSpan = p.span;
        fSmScan = p.scan;
        fSmFuse = p.fuse;
        fSmField = p.field;
        fSmForm = p.form;
        fSmCell = p.cell;
        fSmFeed = p.feed;
        fSmMix = p.mix;
        fSmLevel = p.level;
        fSmTime = p.timeSec;
        fSmInGain = p.inGainLin;
        fSmBasis = p.basisSemi;
        fSmInit = true;
    }

    // 1. Block-rate modulation sources & cascading attenuverter router
    const float effLfoRate = std::clamp(p.lfoRateHz * std::pow(2.f, fLfoRateFb * 2.5f), 0.01f, 25.f);
    const float lfoVal = p.lfoOn ? fMod.stepLfoBlock(effLfoRate, p.lfoWave, n) : 0.f;
    float envSrc = fMod.currentEnv();
    float inBufL[kMaxBlock], inBufR[kMaxBlock];
    if (fIsFx) {
        for (int i = 0; i < n; ++i) {
            float il = inL ? inL[i] : 0.f;
            float ir = inR ? inR[i] : il;
            if (p.monoIn) {
                const float m = 0.5f * (il + ir);
                il = ir = m;
            }
            inBufL[i] = il;
            inBufR[i] = ir;
        }
        envSrc = fMod.stepEnvFollowerBlock(inBufL, inBufR, n, p.envDepth);
    }

    const float perfMod = std::clamp((fModWheel + fAftertouch) * p.atDepth, 0.f, 1.f);
    float modDest[5] = {};
    float mDst[int(ModDst::Count)] = {};

    if (!fIsFx) {
        // Step Chaos Modulators only when enabled AND referenced by ModNorm or any active Matrix slot (0% CPU when idle/off!)
        bool needRng = (p.modNorm == ModNorm::AllShift || p.modNorm == ModNorm::ChaosMix);
        bool needAttr = (p.modNorm == ModNorm::AllAttract || p.modNorm == ModNorm::ChaosMix);
        bool needWnd = (p.modNorm == ModNorm::AllWander || p.modNorm == ModNorm::ChaosMix);
        for (int s = 0; s < 4; ++s) {
            if (p.matrix[s].dst == 0) continue;
            const auto src = ModSrc(p.matrix[s].src);
            if (src == ModSrc::ShiftReg || src == ModSrc::ShiftGate) needRng = true;
            if (src == ModSrc::AttrX || src == ModSrc::AttrY || src == ModSrc::AttrZ) needAttr = true;
            if (src == ModSrc::WndStep || src == ModSrc::WndSmooth || src == ModSrc::WndJitter) needWnd = true;
        }
        fMod.stepChaosBlock(p.rngRateHz, p.rngClocked, p.rngChaos, p.rngSlew,
                            p.attrSpeed, p.attrBal, p.wndRateHz, p.wndCluster, p.wndLag,
                            p.rngOn && needRng, p.attrOn && needAttr, p.wndOn && needWnd, n);
        const float keyNorm = std::clamp((fGlideNote - 48.f) / 36.f, -1.f, 1.f);
        fMod.routeMatrix(p.matrix, lfoVal, envSrc, perfMod, fVelGain, keyNorm, mDst,
                         p.rngOn, p.attrOn, p.wndOn);
        fLfoRateFb = mDst[int(ModDst::LfoRate)];
    }
    fMod.routeQuick(p.modNorm, envSrc, lfoVal, p.lfoDepth, fIsFx ? 1.f : p.envDepth, perfMod, p.atten, modDest,
                    p.rngOn, p.attrOn, p.wndOn);

    // Parameter smoothing per sample (~8 ms)
    const float sm = 1.f - std::exp(-1.f / (0.008f * kRateF));
    const float glideCoeff = (p.glideSec > 0.001f) ? (1.f - std::exp(-3.5f / (p.glideSec * kRateF))) : 1.f;

    const int algo = std::clamp(p.algorithm, 0, kNumAlgos - 1);
    ProcMode procMode = fIsFx ? p.fxProcMode : algoInfo(algo).proc;
    if (!fIsFx && p.procMode > 0) procMode = ProcMode(std::clamp(p.procMode - 1, 0, 2));
    // Algo 1 uses FUSE CCW for audio-rate delay mod instead of chorus
    const bool allowChorus = fIsFx || (algo != 1);
    // Algo 0, 2, 5, 7 (ORIGIN), 8, 12, 14, 15 (ABYSS), and 16, 17, 19, 20, 21, 23 (XENOS) boost filter reso on FUSE CW
    const bool algoResoBoost = !fIsFx && (algo == 0 || algo == 2 || algo == 5 || algo == 7 ||
                                          algo == 8 || algo == 12 || algo == 14 || algo == 15 ||
                                          algo == 16 || algo == 17 || algo == 19 ||
                                          algo == 20 || algo == 21 || algo == 23);

    // 2. Per-sample signal chain: Generator/Input -> FUSE/FIELD -> Pre-FX VCA -> Processor -> MIX
    for (int i = 0; i < n; ++i) {
        fSmMorph += (p.morph - fSmMorph) * sm;
        fSmWarp += (p.warp - fSmWarp) * sm;
        fSmSpan += (p.span - fSmSpan) * sm;
        fSmScan += (p.scan - fSmScan) * sm;
        fSmFuse += (p.fuse - fSmFuse) * sm;
        fSmField += (p.field - fSmField) * sm;
        fSmForm += (p.form - fSmForm) * sm;
        fSmCell += (p.cell - fSmCell) * sm;
        fSmFeed += (p.feed - fSmFeed) * sm;
        fSmMix += (p.mix - fSmMix) * sm;
        fSmLevel += (p.level - fSmLevel) * sm;
        fSmTime += (p.timeSec - fSmTime) * sm;
        fSmInGain += (p.inGainLin - fSmInGain) * sm;
        fSmBasis += (p.basisSemi - fSmBasis) * sm;

        float sigL = 0.f, sigR = 0.f;
        float audioModTap = 0.f;
        float effField = fSmField;
        float effTime = fSmTime;
        float effForm = fSmForm;
        float effCell = fSmCell;
        float effFeed = fSmFeed;

        if (!fIsFx) {
            // Synth quick targets: [0]=MORPH, [1]=BASIS, [2]=FIELD, [3]=TIME, [4]=FORM
            // Summed with 4-slot Routing Matrix (mDst[ModDst::*])
            const float effMorph = std::clamp(fSmMorph + (modDest[0] + mDst[int(ModDst::Morph)]) * 0.65f, 0.f, 1.f);
            const float effWarp = std::clamp(fSmWarp + mDst[int(ModDst::Warp)] * 0.85f, -1.f, 1.f);
            const float effSpan = std::clamp(fSmSpan + mDst[int(ModDst::Span)] * 0.85f, -1.f, 1.f);
            const float effScan = std::clamp(fSmScan + mDst[int(ModDst::Scan)] * 0.65f, 0.f, 1.f);
            const float effFuse = std::clamp(fSmFuse + mDst[int(ModDst::Fuse)] * 0.85f, -1.f, 1.f);
            const float basisModSemi = (modDest[1] + mDst[int(ModDst::Basis)]) * 12.f;
            effField = std::clamp(fSmField + (modDest[2] + mDst[int(ModDst::Field)]) * 0.85f, -1.f, 1.f);
            effTime = std::clamp(fSmTime * std::pow(2.f, (modDest[3] + mDst[int(ModDst::Time)]) * 1.5f), 0.002f, 1.500f);
            effForm = std::clamp(fSmForm + (modDest[4] + mDst[int(ModDst::Form)]) * 0.65f, 0.f, 1.f);
            effCell = std::clamp(fSmCell + mDst[int(ModDst::Cell)] * 0.75f, -1.f, 1.f);
            effFeed = std::clamp(fSmFeed + mDst[int(ModDst::Feed)] * 0.65f, -1.f, 1.f);

            fGlideNote += (fTargetNote - fGlideNote) * glideCoeff;
            const float playNote = p.keyTrack ? fGlideNote : 48.f;
            const float totalNote = playNote + fSmBasis + p.octave * 12.f + p.tuneFineCt * 0.01f + fBendSemi +
                                    basisModSemi;
            const float hz = midiToHz(totalNote);

            fGen.renderSample(algo, hz, effMorph, effScan, effWarp, effSpan, effFuse, p.rngClocked, p.tempoBpm,
                              sigL, sigR, audioModTap);

            // FUSE pre-stage + FIELD DJ filter
            fFilter.process(sigL, sigR, effFuse, effField, allowChorus, algoResoBoost);

            // Pre-FX stereo VCA (note-off gates dry voice while Processor & Shimmer tails ring out!)
            const float env = fMod.stepGateEnvSample(fGate, p.drone, p.attackSec, p.releaseSec, fVelGain);
            const float levelMod = std::clamp(fSmLevel + mDst[int(ModDst::Level)] * 0.85f, 0.f, 1.25f);
            const float vca = env * levelMod;
            sigL *= vca;
            sigR *= vca;
        } else {
            // FX modulation targets: [0]=FIELD, [1]=TIME, [2]=FORM, [3]=CELL, [4]=FEED
            effField = std::clamp(fSmField + modDest[0] * 0.85f, -1.f, 1.f);
            effTime = std::clamp(fSmTime * std::pow(2.f, modDest[1] * 1.5f), 0.002f, 1.500f);
            effForm = std::clamp(fSmForm + modDest[2] * 0.65f, 0.f, 1.f);
            effCell = std::clamp(fSmCell + modDest[3] * 0.75f, -1.f, 1.f);
            effFeed = std::clamp(fSmFeed + modDest[4] * 0.60f, -1.f, 1.f);

            sigL = inBufL[i] * fSmInGain;
            sigR = inBufR[i] * fSmInGain;
            if (p.softClipIn) {
                sigL = softClip(sigL);
                sigR = softClip(sigR);
            }
            // Dry pass-through when MIX == 0 and FIELD == 0 and FUSE == 0 and Shimmer == Off
            if (fSmMix > 0.0005f || std::fabs(effField) > 0.003f || std::fabs(fSmFuse) > 0.002f) {
                fFilter.process(sigL, sigR, fSmFuse, effField, true, false);
            }
        }

        // Processor (Chamber Metallic / Diffuse / BBD Taps)
        float wetL = 0.f, wetR = 0.f;
        const float cellHz = cellShiftHz(effCell);
        fProcessor.processSample(procMode, sigL, sigR, effTime, effForm, p.seed, cellHz, effFeed, audioModTap,
                                 wetL, wetR);

        // Equal-power-ish dry/wet blend (MIX=0 gives exact dry pass-through on FX)
        const float m = std::clamp(fSmMix + (fIsFx ? 0.f : mDst[int(ModDst::Mix)] * 0.65f), 0.f, 1.f);
        const float dryGain = (m <= 0.0005f) ? 1.f : std::cos(m * 0.5f * kPi);
        const float wetGain = (m <= 0.0005f) ? 0.f : std::sin(m * 0.5f * kPi);
        outL[i] = sigL * dryGain + wetL * wetGain;
        outR[i] = sigR * dryGain + wetR * wetGain;
    }

    // 3. Optional toggleable Shimmer stage (0% CPU when shimmerOn == false)
    const float effShmMix = std::clamp(p.shimmerMix + (fIsFx ? 0.f : mDst[int(ModDst::ShmMix)] * 0.65f), 0.f, 1.f);
    const float effShmDecay = std::clamp(p.shimmerDecay + (fIsFx ? 0.f : mDst[int(ModDst::ShmDecay)] * 0.65f), 0.f, 1.f);
    const float effShmTone = std::clamp(p.shimmerToneHz * std::pow(2.f, fIsFx ? 0.f : mDst[int(ModDst::ShmTone)] * 1.8f),
                                        900.f, 8000.f);
    fShimmer.processBlock(outL, outR, n, p.shimmerOn, effShmMix, p.shimmerPitchSemi, effShmDecay, effShmTone);

    // 4. Final gentle output ceiling (only engages on hot peaks; leaves normal signals linear)
    for (int i = 0; i < n; ++i) {
        if (std::fabs(outL[i]) > 0.95f) outL[i] = 0.95f * softClip(outL[i] / 0.95f);
        if (std::fabs(outR[i]) > 0.95f) outR[i] = 0.95f * softClip(outR[i] / 0.95f);
    }
}

} // namespace maquina::aether
