// NebelHost.cpp - Maquina Nebel host wrapper around the vendored Clouds
// Superparasites firmware (mutable-instruments/third_party/eurorack/supercell).
//
// Runs clouds::GranularProcessor at 32 kHz in 32-frame blocks, saving/restoring
// stmlib::Random::state() around every call so multiple plugin instances stay
// bit-for-bit isolated.
//
// SPDX-License-Identifier: GPL-3.0-only
#include "NebelHost.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "stmlib/dsp/dsp.h"
#include "stmlib/utils/random.h"
#include "supercell/dsp/granular_processor.h"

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

struct NebelHost::Engine {
    uint32_t seed = 1u;
    uint32_t rng = 1u;

    // Hardware Clouds / Supercell memory pools (exact sizes from supercell.cc)
    uint8_t blockMem[118784];
    uint8_t blockCcm[65536 - 128];

    clouds::GranularProcessor proc;
    clouds::ShortFrame inBuf[kBlock];
    clouds::ShortFrame outBuf[kBlock];

    // Smoothed parameters (following Supercell cv_scaler pot smoothing)
    float pos = 0.5f, size = 0.5f, pitch = 0.0f, density = 0.5f, texture = 0.5f;
    float dryWet = 0.5f, stereo = 0.5f, feedback = 0.25f, reverb = 0.3f;
    float inGain = 1.0f;
    bool first = true;

    // MIDI & tempo sync state
    int midiNote = 60;
    bool gate = false;
    bool capturePulse = false;
    float pitchBendSt = 0.0f;
    double clockPhase = 0.0;

    // Zeroed allocation, matching STM32 .bss
    static void* operator new(size_t sz) { return std::calloc(1, sz); }
    static void operator delete(void* p) { std::free(p); }

    explicit Engine(uint32_t s) : seed(s ? s : 1u), rng(s ? s : 1u)
    {
        initProc();
    }

    void initProc()
    {
        rng = seed;
        std::memset(blockMem, 0, sizeof blockMem);
        std::memset(blockCcm, 0, sizeof blockCcm);
        stmlib::Random::Seed(rng);
        proc.Init(blockMem, sizeof blockMem, blockCcm, sizeof blockCcm);
        proc.set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
        proc.set_quality(0);
        proc.Prepare();
        rng = stmlib::Random::state();
        first = true;
        midiNote = 60;
        gate = false;
        capturePulse = false;
        pitchBendSt = 0.0f;
        clockPhase = 0.0;
    }
};

NebelHost::NebelHost(const VoiceDef& def, uint32_t seed)
    : fDef(def)
    , fDefaults(def.numParams, 0.0f)
    , fValues(def.numParams)
    , fEngine(new Engine(seed))
{
    for (uint32_t i = 0; i < def.numParams; ++i) {
        fDefaults[i] = float(def.params[i].def);
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
    }

    static const char* const kSyms[kNumIx] = {
        "mode", "quality",
        "position", "size", "pitch", "density", "texture",
        "dry_wet", "stereo", "feedback", "reverb",
        "freeze", "reverse", "sync", "in_gain", "midi_pitch",
    };
    for (int i = 0; i < kNumIx; ++i)
        fIx[i] = findSymbol(def, kSyms[i]);

    setSampleRate(48000.0);
}

NebelHost::~NebelHost() = default;

void NebelHost::setSampleRate(double hostRate)
{
    fStream.setup(hostRate, kEngineRate, true);
    resetTiming();
}

void NebelHost::resetTiming()
{
    fStream.reset();
    fEventHead = fEventCount = 0;
    fEngine->initProc();
}

void NebelHost::setParam(uint32_t index, float value)
{
    if (index >= fDef.numParams) return;
    const VoiceParam& p = fDef.params[index];
    float lo = float(p.fwMin + p.offset), hi = float(p.fwMax + p.offset);
    if (p.kind != ParamKind::Int) {
        lo = 0.0f;
        hi = p.kind == ParamKind::Toggle ? 1.0f : float(p.numLabels - 1);
    }
    fValues[index].store(std::clamp(std::round(value), lo, hi), std::memory_order_relaxed);
}

float NebelHost::getParam(uint32_t index) const
{
    return index < fDef.numParams ? fValues[index].load(std::memory_order_relaxed) : 0.0f;
}

float NebelHost::defaultParam(uint32_t index) const
{
    return index < fDef.numParams ? fDefaults[index] : 0.0f;
}

void NebelHost::resetToDefaults()
{
    for (uint32_t i = 0; i < fDef.numParams; ++i)
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
}

void NebelHost::setTempo(double bpm)
{
    if (bpm >= 20.0 && bpm <= 400.0)
        fTempo.store(bpm, std::memory_order_relaxed);
}

int NebelHost::paramInt(int index) const
{
    if (index < 0 || uint32_t(index) >= fDef.numParams) return 0;
    return int(std::lround(fValues[index].load(std::memory_order_relaxed)));
}

void NebelHost::pushEvent(const Event& e)
{
    if (fEventCount >= kMaxEvents) return;
    fEvents[(fEventHead + fEventCount) % kMaxEvents] = e;
    ++fEventCount;
}

void NebelHost::noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::NoteOn, uint8_t(note & 127), uint8_t(velocity & 127), 0 });
}

void NebelHost::noteOff(uint32_t frameOffset, uint8_t note)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::NoteOff, uint8_t(note & 127), 0, 0 });
}

void NebelHost::pitchBend(uint32_t frameOffset, int32_t value)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Bend, 0, 0, value });
}

void NebelHost::controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value)
{
    pushEvent({ fStream.engineFrameAt(frameOffset), EventKind::Cc, uint8_t(controller & 127), uint8_t(value & 127), 0 });
}

void NebelHost::applyEvent(const Event& e)
{
    Engine& en = *fEngine;
    switch (e.kind) {
    case EventKind::NoteOn:
        en.midiNote = int(e.a);
        en.gate = true;
        en.capturePulse = true;
        break;
    case EventKind::NoteOff:
        if (int(e.a) == en.midiNote) en.gate = false;
        break;
    case EventKind::Bend:
        en.pitchBendSt = float(e.value) * (2.0f / 8192.0f);
        break;
    case EventKind::Cc:
        if (e.a == 120 || e.a == 123) {
            en.gate = false;
            en.capturePulse = false;
        }
        break;
    }
}

void NebelHost::runBlock(uint64_t firstFrame, const float* inL, const float* inR, float* outL, float* outR)
{
    Engine& e = *fEngine;
    const double blockEnd = double(firstFrame + kBlock);
    while (fEventCount > 0 && fEvents[fEventHead].frame < blockEnd) {
        applyEvent(fEvents[fEventHead]);
        fEventHead = (fEventHead + 1) % kMaxEvents;
        --fEventCount;
    }

    const int mode = std::clamp(paramInt(fIx[kMode]), 0, int(clouds::PLAYBACK_MODE_LAST) - 1);
    const int qual = std::clamp(paramInt(fIx[kQuality]), 0, 3);
    const bool freeze = paramInt(fIx[kFreeze]) != 0;
    const bool reverse = paramInt(fIx[kReverse]) != 0;
    const bool sync = paramInt(fIx[kSync]) != 0;
    const bool midiPitch = paramInt(fIx[kMidiPitch]) != 0;

    const float tPos = float(std::clamp(paramInt(fIx[kPosition]), 0, 127)) / 127.0f;
    const float tSize = float(std::clamp(paramInt(fIx[kSize]), 0, 127)) / 127.0f;
    const float tDens = float(std::clamp(paramInt(fIx[kDensity]), 0, 127)) / 127.0f;
    const float tText = float(std::clamp(paramInt(fIx[kTexture]), 0, 127)) / 127.0f;
    const float tDw = float(std::clamp(paramInt(fIx[kDryWet]), 0, 127)) / 127.0f;
    const float tStereo = float(std::clamp(paramInt(fIx[kStereo]), 0, 127)) / 127.0f;
    const float tFb = float(std::clamp(paramInt(fIx[kFeedback]), 0, 127)) / 127.0f;
    const float tRev = float(std::clamp(paramInt(fIx[kReverb]), 0, 127)) / 127.0f;
    const float tInGain = std::pow(10.0f, float(std::clamp(paramInt(fIx[kInGain]), -12, 18)) / 20.0f);

    const float midiSt = midiPitch ? float(e.midiNote - 60) : 0.0f;
    const float tPitch = std::clamp(float(paramInt(fIx[kPitch])) + midiSt + e.pitchBendSt, -48.0f, 48.0f);

    if (e.first) {
        e.pos = tPos; e.size = tSize; e.pitch = tPitch; e.density = tDens; e.texture = tText;
        e.dryWet = tDw; e.stereo = tStereo; e.feedback = tFb; e.reverb = tRev; e.inGain = tInGain;
        e.first = false;
    } else {
        // Gentle per-block smoothing (1000 blocks/sec at 32 kHz / 32)
        e.pos += 0.08f * (tPos - e.pos);
        e.size += 0.06f * (tSize - e.size);
        e.pitch += 0.15f * (tPitch - e.pitch);
        e.density += 0.08f * (tDens - e.density);
        e.texture += 0.08f * (tText - e.texture);
        e.dryWet += 0.15f * (tDw - e.dryWet);
        e.stereo += 0.10f * (tStereo - e.stereo);
        e.feedback += 0.10f * (tFb - e.feedback);
        e.reverb += 0.10f * (tRev - e.reverb);
        e.inGain += 0.10f * (tInGain - e.inGain);
    }

    // Tempo-synced clock pulse (quarter note pulse at host BPM) into capture
    bool syncPulse = false;
    if (sync) {
        const double bpm = std::clamp(fTempo.load(std::memory_order_relaxed), 30.0, 300.0);
        const double beatsPerBlock = (bpm / 60.0) * (double(kBlock) / kEngineRate);
        e.clockPhase += beatsPerBlock;
        if (e.clockPhase >= 1.0) {
            e.clockPhase -= std::floor(e.clockPhase);
            syncPulse = true;
        }
    } else {
        e.clockPhase = 0.0;
    }

    stmlib::Random::Seed(e.rng);

    e.proc.set_playback_mode(static_cast<clouds::PlaybackMode>(mode));
    e.proc.set_quality(qual);

    clouds::Parameters* p = e.proc.mutable_parameters();
    p->position = e.pos;
    p->size = e.size;
    p->pitch = e.pitch;
    p->density = e.density;
    p->texture = e.texture;
    p->dry_wet = e.dryWet;
    p->stereo_spread = e.stereo;
    p->feedback = e.feedback;
    p->reverb = e.reverb;
    p->freeze = freeze;
    p->granular.reverse = reverse;
    p->capture = e.capturePulse || syncPulse;
    p->gate = e.gate || syncPulse;
    e.capturePulse = false;

    // Kammerl Beat-Repeat parameter mapping (matching supercell/cv_scaler.cc)
    p->kammerl.slice_selection = e.pos;
    p->kammerl.slice_modulation = e.texture;
    p->kammerl.size_modulation = e.density;
    p->kammerl.probability = e.dryWet;
    p->kammerl.clock_divider = e.stereo;
    p->kammerl.pitch_mode = e.feedback;
    p->kammerl.distortion = e.reverb;
    p->kammerl.pitch = std::clamp((e.pitch + 24.0f) / 48.0f, 0.0f, 1.0f);

    // Prepare() handles mode / quality reallocation and STFT / WSOLA background work
    e.proc.Prepare();

    // Float -> 16-bit ShortFrame (matching Clouds codec)
    for (int i = 0; i < kBlock; ++i) {
        const float l = (inL ? inL[i] : 0.0f) * e.inGain;
        const float r = (inR ? inR[i] : l) * e.inGain;
        e.inBuf[i].l = stmlib::Clip16(int32_t(l * 32767.0f));
        e.inBuf[i].r = stmlib::Clip16(int32_t(r * 32767.0f));
    }

    e.proc.Process(e.inBuf, e.outBuf, kBlock);

    for (int i = 0; i < kBlock; ++i) {
        const float ol = float(e.outBuf[i].l) * (1.0f / 32768.0f);
        const float or_ = float(e.outBuf[i].r) * (1.0f / 32768.0f);
        outL[i] = std::isfinite(ol) ? ol : 0.0f;
        outR[i] = std::isfinite(or_) ? or_ : 0.0f;
    }

    e.rng = stmlib::Random::state();
}

void NebelHost::process(const float* inL, const float* inR, float* outL, float* outR, uint32_t frames)
{
    fStream.process(inL, inR, outL, outR, frames,
                    [this](uint64_t firstFrame, const float* bInL, const float* bInR, float* bOutL, float* bOutR) {
                        runBlock(firstFrame, bInL, bInR, bOutL, bOutR);
                    });
}

} // namespace maquina
