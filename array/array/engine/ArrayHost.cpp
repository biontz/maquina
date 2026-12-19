// ArrayHost.cpp - Maquina Array host wrapper around array_dsp::Engine.
// SPDX-License-Identifier: GPL-3.0-only
#include "ArrayHost.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace maquina {

namespace {

int findSymbol(const VoiceDef& d, const char* sym)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, sym))
            return int(i);
    return -1;
}

} // namespace

ArrayHost::ArrayHost(const VoiceDef& def, uint32_t seed)
    : fDef(def)
    , fDefaults(def.numParams, 0.0f)
    , fValues(def.numParams)
    , fEngine(std::make_unique<array_dsp::Engine>(seed))
{
    for (uint32_t i = 0; i < def.numParams; ++i) {
        fDefaults[i] = float(def.params[i].def);
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
    }

    static const char* const kSyms[kNumIx] = {
        "time", "density", "size", "shape", "pitch",
        "rand_time", "rand_size", "rand_shape", "rand_pitch",
        "feedback", "dry_wet", "reverb",
        "quality", "freeze", "seed_mode", "sync",
        "source", "wt_bank", "in_gain", "stereo", "midi_pitch",
    };
    for (int i = 0; i < kNumIx; ++i)
        fIx[i] = findSymbol(def, kSyms[i]);

    setSampleRate(kEngineRate);
}

ArrayHost::~ArrayHost() = default;

void ArrayHost::setSampleRate(double hostRate)
{
    fStream.setup(hostRate, kEngineRate, true);
    resetTiming();
}

void ArrayHost::resetTiming()
{
    fStream.reset();
    fEventHead = fEventCount = 0;
    fStackSize = 0;
    fSustainPedal = false;
    std::memset(fHeld, 0, sizeof fHeld);
    std::memset(fSustained, 0, sizeof fSustained);
    fEngine->reset();
}

void ArrayHost::setParam(uint32_t index, float value)
{
    if (index >= fDef.numParams) return;
    fValues[index].store(value, std::memory_order_relaxed);
}

float ArrayHost::getParam(uint32_t index) const
{
    return index < fDef.numParams ? fValues[index].load(std::memory_order_relaxed) : 0.0f;
}

float ArrayHost::defaultParam(uint32_t index) const
{
    return index < fDef.numParams ? fDefaults[index] : 0.0f;
}

void ArrayHost::resetToDefaults()
{
    for (uint32_t i = 0; i < fDef.numParams; ++i)
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
}

void ArrayHost::setTempo(double bpm)
{
    if (bpm >= 20.0 && bpm <= 400.0)
        fTempo.store(bpm, std::memory_order_relaxed);
}

int ArrayHost::paramInt(int index) const
{
    if (index < 0 || uint32_t(index) >= fDef.numParams) return 0;
    return int(std::lround(fValues[index].load(std::memory_order_relaxed)));
}

array_dsp::Params ArrayHost::engineParams() const
{
    array_dsp::Params p;
    if (fIx[kTime] >= 0)      p.time = paramInt(fIx[kTime]);
    if (fIx[kDensity] >= 0)   p.density = paramInt(fIx[kDensity]);
    if (fIx[kSize] >= 0)      p.size = paramInt(fIx[kSize]);
    if (fIx[kShape] >= 0)     p.shape = paramInt(fIx[kShape]);
    if (fIx[kPitch] >= 0)     p.pitch = paramInt(fIx[kPitch]);
    if (fIx[kRandTime] >= 0)  p.randTime = paramInt(fIx[kRandTime]);
    if (fIx[kRandSize] >= 0)  p.randSize = paramInt(fIx[kRandSize]);
    if (fIx[kRandShape] >= 0) p.randShape = paramInt(fIx[kRandShape]);
    if (fIx[kRandPitch] >= 0) p.randPitch = paramInt(fIx[kRandPitch]);
    if (fIx[kFeedback] >= 0)  p.feedback = paramInt(fIx[kFeedback]);
    if (fIx[kDryWet] >= 0)    p.dryWet = paramInt(fIx[kDryWet]);
    if (fIx[kReverb] >= 0)    p.reverb = paramInt(fIx[kReverb]);
    if (fIx[kQuality] >= 0)   p.quality = paramInt(fIx[kQuality]);
    if (fIx[kFreeze] >= 0)    p.freeze = paramInt(fIx[kFreeze]) != 0;
    if (fIx[kSeedMode] >= 0)  p.seedMode = paramInt(fIx[kSeedMode]);
    if (fIx[kSync] >= 0)      p.sync = paramInt(fIx[kSync]) != 0;
    if (fIx[kSource] >= 0)    p.source = paramInt(fIx[kSource]);
    if (fIx[kWtBank] >= 0)    p.wtBank = paramInt(fIx[kWtBank]);
    if (fIx[kInGain] >= 0)    p.inGainDb = paramInt(fIx[kInGain]);
    if (fIx[kStereo] >= 0)    p.stereo = paramInt(fIx[kStereo]);
    if (fIx[kMidiPitch] >= 0) p.midiPitch = paramInt(fIx[kMidiPitch]) != 0;
    p.tempo = fTempo.load(std::memory_order_relaxed);
    return p;
}

int ArrayHost::activeGrains() const { return fEngine->activeGrains(); }
bool ArrayHost::inDelayMode() const { return fEngine->inDelayMode(); }
bool ArrayHost::isFrozen() const { return fEngine->isFrozen(); }

void ArrayHost::pushEvent(const Event& e)
{
    if (fEventCount >= kMaxEvents) return;
    fEvents[(fEventHead + fEventCount) % kMaxEvents] = e;
    ++fEventCount;
}

void ArrayHost::noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::NoteOn, uint8_t(note & 127), uint8_t(velocity & 127), 0 });
}

void ArrayHost::noteOff(uint32_t frameOffset, uint8_t note)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::NoteOff, uint8_t(note & 127), 0, 0 });
}

void ArrayHost::pitchBend(uint32_t frameOffset, int32_t value)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Bend, 0, 0, value });
}

void ArrayHost::controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Cc, uint8_t(controller & 127), uint8_t(value & 127), 0 });
}

void ArrayHost::updateMonoNote()
{
    if (fStackSize > 0) {
        const uint8_t top = fStack[fStackSize - 1];
        fEngine->noteOn(top, fVel[top]);
    } else {
        fEngine->allNotesOff();
    }
}

void ArrayHost::applyEvent(const Event& e)
{
    switch (e.kind) {
    case EventKind::NoteOn: {
        const uint8_t n = e.a;
        fHeld[n] = 1;
        fSustained[n] = 0;
        fVel[n] = e.b;
        for (int i = 0; i < fStackSize; ++i) {
            if (fStack[i] == n) {
                for (int j = i; j + 1 < fStackSize; ++j) fStack[j] = fStack[j + 1];
                --fStackSize;
                break;
            }
        }
        if (fStackSize < 128) fStack[fStackSize++] = n;
        fEngine->noteOn(n, e.b);
        break;
    }
    case EventKind::NoteOff: {
        const uint8_t n = e.a;
        fHeld[n] = 0;
        if (fSustainPedal) {
            fSustained[n] = 1;
            break;
        }
        for (int i = 0; i < fStackSize; ++i) {
            if (fStack[i] == n) {
                for (int j = i; j + 1 < fStackSize; ++j) fStack[j] = fStack[j + 1];
                --fStackSize;
                break;
            }
        }
        if (fStackSize > 0) {
            const uint8_t top = fStack[fStackSize - 1];
            fEngine->noteOn(top, fVel[top]);
        } else {
            fEngine->noteOff(n);
        }
        break;
    }
    case EventKind::Bend:
        fEngine->setPitchBend(float(e.value) * (2.0f / 8192.0f));
        break;
    case EventKind::Cc:
        if (e.a == 1) {
            fEngine->setModWheel(float(e.b) / 127.0f);
        } else if (e.a == 64) {
            const bool down = e.b >= 64;
            if (fSustainPedal && !down) {
                fSustainPedal = false;
                int dst = 0;
                for (int i = 0; i < fStackSize; ++i) {
                    const uint8_t n = fStack[i];
                    if (fHeld[n]) fStack[dst++] = n;
                    else fSustained[n] = 0;
                }
                fStackSize = dst;
                updateMonoNote();
            } else {
                fSustainPedal = down;
            }
        } else if (e.a == 120 || e.a == 123) {
            fStackSize = 0;
            fSustainPedal = false;
            std::memset(fHeld, 0, sizeof fHeld);
            std::memset(fSustained, 0, sizeof fSustained);
            fEngine->allNotesOff();
        }
        break;
    }
}

void ArrayHost::runBlock(uint64_t firstFrame, const float* inL, const float* inR, float* outL, float* outR)
{
    const double blockEnd = double(firstFrame + kBlock);
    while (fEventCount > 0 && fEvents[fEventHead].frame < blockEnd) {
        applyEvent(fEvents[fEventHead]);
        fEventHead = (fEventHead + 1) % kMaxEvents;
        --fEventCount;
    }
    const array_dsp::Params p = engineParams();
    fEngine->processBlock(p, inL, inR, outL, outR, kBlock);
}

void ArrayHost::process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames)
{
    fStream.process(inL, inR, outL, outR, frames,
                    [this](uint64_t firstFrame, const float* bInL, const float* bInR, float* bOutL, float* bOutR) {
                        runBlock(firstFrame, bInL, bInR, bOutL, bOutR);
                    });
}

} // namespace maquina
