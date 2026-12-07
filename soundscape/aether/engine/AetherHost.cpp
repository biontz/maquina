// AetherHost.cpp - Maquina Aether & Maquina Aether FX host wrapper.
// SPDX-License-Identifier: GPL-3.0-only
#include "AetherHost.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "AetherUnits.hpp"

namespace maquina {

namespace {

int findSymbol(const VoiceDef& d, const char* symbol)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, symbol)) return int(i);
    return -1;
}

const char* const kSymbols[] = {
    "algorithm", "basis", "octave", "tune_fine", "key_track", "morph", "warp", "span", "scan", "fuse",
    "mode", "level", "attack", "release", "glide", "velocity",
    "fx_mode", "proc_mode", "in_gain", "input_mode", "soft_clip",
    "field", "time", "form", "cell", "seed", "feed", "mix", "sync",
    "shimmer_on", "shimmer_mix", "shimmer_pitch", "shimmer_decay", "shimmer_tone",
    "mod_norm", "lfo_rate", "lfo_wave", "lfo_depth", "env_depth", "at_depth", "env_sens",
    "mod_morph", "mod_basis", "mod_field", "mod_time", "mod_form", "mod_cell", "mod_feed",
    "rng_mode", "rng_rate", "rng_chaos", "rng_slew",
    "sloth_speed", "sloth_bal",
    "wog_mode", "wog_rate", "wog_ego", "wog_lag",
    "m1_src", "m1_dst", "m1_amt", "m1_off",
    "m2_src", "m2_dst", "m2_amt", "m2_off",
    "m3_src", "m3_dst", "m3_amt", "m3_off",
    "m4_src", "m4_dst", "m4_amt", "m4_off",
    "lfo_on", "rng_on", "sloth_on", "wog_on",
};

} // namespace

AetherHost::AetherHost(const VoiceDef& def, uint32_t seed)
    : fDef(def), fDefaults(def.numParams, 0.f), fValues(def.numParams),
      fEngine(new aether::Engine(seed, def.voice == kAetherFxVoice))
{
    static_assert(sizeof kSymbols / sizeof kSymbols[0] == kNumIx, "a symbol per parameter index");
    for (uint32_t i = 0; i < def.numParams; ++i) {
        fDefaults[i] = float(def.params[i].def);
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
    }
    for (int k = 0; k < kNumIx; ++k) fIx[k] = findSymbol(def, kSymbols[k]);
    fEngine->setParams(engineParams());
    setSampleRate(kEngineRate);
}

AetherHost::~AetherHost() = default;

void AetherHost::setSampleRate(double hostRate)
{
    fStream.setup(hostRate, kEngineRate, isFx());
    resetTiming();
}

void AetherHost::resetTiming()
{
    fStream.reset();
    fEventHead = fEventCount = 0;
}

void AetherHost::setTempo(double bpm)
{
    if (bpm > 0.0) fTempo.store(bpm, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// parameters

void AetherHost::setParam(uint32_t index, float value)
{
    if (index >= fDef.numParams) return;
    const VoiceParam& p = fDef.params[index];
    float lo = float(p.fwMin + p.offset), hi = float(p.fwMax + p.offset);
    if (p.kind != ParamKind::Int) {
        lo = 0.f;
        hi = p.kind == ParamKind::Toggle ? 1.f : float(p.numLabels - 1);
    }
    fValues[index].store(std::clamp(std::round(value), lo, hi), std::memory_order_relaxed);
}

float AetherHost::getParam(uint32_t index) const
{
    return index < fDef.numParams ? fValues[index].load(std::memory_order_relaxed) : 0.f;
}

float AetherHost::defaultParam(uint32_t index) const { return index < fDef.numParams ? fDefaults[index] : 0.f; }

void AetherHost::resetToDefaults()
{
    for (uint32_t i = 0; i < fDef.numParams; ++i) fValues[i].store(fDefaults[i], std::memory_order_relaxed);
}

int AetherHost::paramInt(int index) const
{
    return index < 0 ? 0 : int(std::lround(fValues[uint32_t(index)].load(std::memory_order_relaxed)));
}

aether::Params AetherHost::engineParams() const
{
    namespace au = aether;
    auto v = [this](Ix k) { return paramInt(fIx[k]); };
    auto pct = [&](Ix k) { return float(v(k)) * 0.01f; };
    au::Params p;
    p.isFx = isFx();

    const double bpm = fTempo.load(std::memory_order_relaxed);
    p.tempoBpm = float(bpm > 0.0 ? bpm : 120.0);

    if (!p.isFx) {
        p.algorithm = std::clamp(v(kAlgorithm), 0, au::kNumAlgos - 1);
        p.basisSemi = float(v(kBasis));
        p.octave = float(v(kOctave));
        p.tuneFineCt = float(v(kTuneFine));
        p.keyTrack = fIx[kKeyTrack] < 0 || v(kKeyTrack) != 0;
        p.morph = pct(kMorph);
        p.warp = pct(kWarp);
        p.span = pct(kSpan);
        p.scan = pct(kScan);
        p.fuse = pct(kFuse);

        p.drone = v(kMode) != 0;
        p.procMode = std::clamp(v(kProcMode), 0, 3);
        p.level = pct(kLevel);
        p.attackSec = au::logValue(au::kAttackCurve, v(kAttack));
        p.releaseSec = au::logValue(au::kReleaseCurve, v(kRelease));
        p.glideSec = au::glideSeconds(v(kGlide));
        p.velocityAmt = pct(kVelocity);

        p.envDepth = pct(kEnvDepth);
        p.atDepth = pct(kAtDepth);
        p.atten[0] = pct(kModMorph);
        p.atten[1] = pct(kModBasis);
        p.atten[2] = pct(kModField);
        p.atten[3] = pct(kModTime);
        p.atten[4] = pct(kModForm);

        // Chaos Modulators
        p.rngOn = fIx[kRngOn] < 0 || v(kRngOn) != 0;
        p.rngClocked = v(kRngMode) != 0;
        p.rngRateHz = au::modClockHz(au::kRngRateCurve, v(kRngRate), p.rngClocked, bpm);
        p.rngChaos = pct(kRngChaos);
        p.rngSlew = pct(kRngSlew);
        p.attrOn = fIx[kSlothOn] < 0 || v(kSlothOn) != 0;
        p.attrSpeed = au::AttrSpeed(std::clamp(v(kSlothSpeed), 0, 3));
        p.attrBal = pct(kSlothBal);
        p.wndOn = fIx[kWogOn] < 0 || v(kWogOn) != 0;
        p.wndClocked = v(kWogMode) != 0;
        p.wndRateHz = au::modClockHz(au::kWogRateCurve, v(kWogRate), p.wndClocked, bpm);
        p.wndCluster = pct(kWogEgo);
        p.wndLag = pct(kWogLag);

        // 4-Slot Routing Matrix
        const Ix srcIx[4] = { kM1Src, kM2Src, kM3Src, kM4Src };
        const Ix dstIx[4] = { kM1Dst, kM2Dst, kM3Dst, kM4Dst };
        const Ix amtIx[4] = { kM1Amt, kM2Amt, kM3Amt, kM4Amt };
        const Ix offIx[4] = { kM1Off, kM2Off, kM3Off, kM4Off };
        for (int s = 0; s < 4; ++s) {
            p.matrix[s].src = uint8_t(std::clamp(v(srcIx[s]), 0, int(au::ModSrc::Count) - 1));
            p.matrix[s].dst = uint8_t(std::clamp(v(dstIx[s]), 0, int(au::ModDst::Count) - 1));
            p.matrix[s].amt = pct(amtIx[s]);
            p.matrix[s].off = pct(offIx[s]);
        }
    } else {
        p.fxProcMode = au::ProcMode(std::clamp(v(kFxMode), 0, 2));
        p.inGainLin = std::pow(10.f, float(v(kInGain)) / 20.f);
        p.monoIn = v(kInputMode) != 0;
        p.softClipIn = v(kSoftClip) != 0;
        p.fuse = pct(kFuse);

        p.envDepth = pct(kEnvSens);
        p.atten[0] = pct(kModField);
        p.atten[1] = pct(kModTime);
        p.atten[2] = pct(kModForm);
        p.atten[3] = pct(kModCell);
        p.atten[4] = pct(kModFeed);
    }

    p.field = pct(kField);
    const bool sync = v(kSync) != 0;
    p.timeSec = au::timeSeconds(v(kTime), sync, fTempo.load(std::memory_order_relaxed));
    p.form = pct(kForm);
    p.cell = pct(kCell);
    p.seed = std::clamp(v(kSeed), 0, 127);
    p.feed = pct(kFeed);
    p.mix = pct(kMix);

    p.shimmerOn = v(kShimmerOn) != 0;
    p.shimmerMix = pct(kShimmerMix);
    p.shimmerPitchSemi = float(std::clamp(v(kShimmerPitch), -12, 12));
    p.shimmerDecay = pct(kShimmerDecay);
    p.shimmerToneHz = au::shimmerToneHz(v(kShimmerTone));

    p.lfoOn = fIx[kLfoOn] < 0 || v(kLfoOn) != 0;
    p.modNorm = au::ModNorm(std::clamp(v(kModNorm), 0, p.isFx ? 3 : 7));
    p.lfoWave = au::LfoWave(std::clamp(v(kLfoWave), 0, 3));
    p.lfoRateHz = au::logValue(au::kLfoRateCurve, v(kLfoRate));
    p.lfoDepth = pct(kLfoDepth);
    return p;
}

// ---------------------------------------------------------------------------
// MIDI events (Synth)

void AetherHost::pushEvent(const Event& e)
{
    if (fEventCount >= kMaxEvents) return;
    fEvents[(fEventHead + fEventCount) % kMaxEvents] = e;
    ++fEventCount;
}

void AetherHost::noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity)
{
    if (isFx() || note > 127) return;
    if (velocity == 0) return noteOff(frameOffset, note);
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::NoteOn, note, velocity, 0 });
}

void AetherHost::noteOff(uint32_t frameOffset, uint8_t note)
{
    if (isFx() || note > 127) return;
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::NoteOff, note, 0, 0 });
}

void AetherHost::pitchBend(uint32_t frameOffset, int32_t value)
{
    if (isFx()) return;
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Bend, 0, 0, value });
}

void AetherHost::controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value)
{
    if (isFx()) return;
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Cc, controller, value, 0 });
}

void AetherHost::aftertouch(uint32_t frameOffset, uint8_t pressure)
{
    if (isFx()) return;
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Aftertouch, pressure, 0, 0 });
}

void AetherHost::updateMonoNote()
{
    if (fStackSize > 0) {
        const uint8_t n = fStack[fStackSize - 1];
        fLastNote = n;
        fLastVel = float(fVel[n]) / 127.f;
        fEngine->setNote(float(n), fLastVel, true);
    } else {
        fEngine->setNote(float(fLastNote), fLastVel, false);
    }
}

void AetherHost::applyEvent(const Event& e)
{
    switch (e.kind) {
    case EventKind::NoteOn: {
        const uint8_t n = e.a & 127;
        fHeld[n] = 1;
        fSustained[n] = 0;
        fVel[n] = e.b;
        // Remove existing occurrence so re-pressed note moves to top of last-note stack
        for (int i = 0; i < fStackSize; ++i) {
            if (fStack[i] == n) {
                std::memmove(fStack + i, fStack + i + 1, size_t(fStackSize - i - 1));
                --fStackSize;
                break;
            }
        }
        if (fStackSize < 128) fStack[fStackSize++] = n;
        updateMonoNote();
        break;
    }
    case EventKind::NoteOff: {
        const uint8_t n = e.a & 127;
        fHeld[n] = 0;
        if (fSustainPedal) {
            fSustained[n] = 1;
        } else {
            for (int i = 0; i < fStackSize; ++i) {
                if (fStack[i] == n) {
                    std::memmove(fStack + i, fStack + i + 1, size_t(fStackSize - i - 1));
                    --fStackSize;
                    break;
                }
            }
            updateMonoNote();
        }
        break;
    }
    case EventKind::Bend:
        fEngine->setPitchBend(2.f * float(std::clamp(e.value, -8192, 8191)) / 8192.f);
        break;
    case EventKind::Aftertouch:
        fEngine->setAftertouch(float(e.a & 127) / 127.f);
        break;
    case EventKind::Cc:
        if (e.a == 1) {
            fEngine->setModWheel(float(e.b & 127) / 127.f);
        } else if (e.a == 64) {
            const bool down = e.b >= 64;
            if (fSustainPedal && !down) {
                // Release all sustained-only notes
                int w = 0;
                for (int i = 0; i < fStackSize; ++i) {
                    const uint8_t n = fStack[i];
                    if (fHeld[n]) fStack[w++] = n;
                    else fSustained[n] = 0;
                }
                fStackSize = w;
                updateMonoNote();
            }
            fSustainPedal = down;
        } else if (e.a == 120 || e.a == 123) {
            std::memset(fHeld, 0, sizeof fHeld);
            std::memset(fSustained, 0, sizeof fSustained);
            fStackSize = 0;
            fSustainPedal = false;
            updateMonoNote();
        }
        break;
    }
}

void AetherHost::runBlock(uint64_t firstFrame, const float* inL, const float* inR, float* outL, float* outR)
{
    fEngine->setParams(engineParams());
    const double blockEnd = double(firstFrame + kBlock);
    while (fEventCount > 0 && fEvents[fEventHead].frame < blockEnd) {
        applyEvent(fEvents[fEventHead]);
        fEventHead = (fEventHead + 1) % kMaxEvents;
        --fEventCount;
    }
    fEngine->render(isFx() ? inL : nullptr, isFx() ? inR : nullptr, outL, outR, kBlock);
}

void AetherHost::process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames)
{
    fStream.process(inL, inR, outL, outR, frames,
                    [this](uint64_t first, const float* il, const float* ir, float* ol, float* orr) {
                        runBlock(first, il, ir, ol, orr);
                    });
}

} // namespace maquina
