// SpiceHost.cpp - Maquina Spice host wrapper around Open303 (libspice.a).
// SPDX-License-Identifier: GPL-3.0-only
#include "SpiceHost.hpp"
#include "SpiceUnits.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "rosic_Open303.h"

namespace maquina {

namespace {

enum Slot : int {
    sTune, sCutoff, sResonance, sEnvMod, sDecay, sAccent, sWaveform, sFilterMode,
    sSlideTime, sAccentDecay, sAmpSustain, sFeedbackHpf, sSquareDrive, sAccentVel,
    kNumSlots
};

const char* const kSlotSymbols[kNumSlots] = {
    "tune", "cutoff", "resonance", "env_mod", "decay", "accent", "waveform", "filter_mode",
    "slide_time", "accent_decay", "amp_sustain", "feedback_hpf", "square_drive", "accent_vel",
};

constexpr int kFilterModes[4] = {
    rosic::TeeBeeFilter::TB_303,
    rosic::TeeBeeFilter::LP_18,
    rosic::TeeBeeFilter::LP_24,
    rosic::TeeBeeFilter::LP_12,
};

int findSymbol(const VoiceDef& d, const char* symbol)
{
    for (uint32_t i = 0; i < d.numParams; ++i)
        if (!std::strcmp(d.params[i].symbol, symbol)) return int(i);
    return -1;
}

} // namespace

struct SpiceHost::Engine {
    rosic::Open303 core;
    int last[kNumSlots];

    Engine()
    {
        for (int i = 0; i < kNumSlots; ++i) last[i] = -99999;
        // matches MipMappedWaveTable constructor default (36.9 dB -> param 78) so
        // init does not redundantly recompute the square FFT mipmap
        last[sSquareDrive] = 78;
        core.sequencer.setMode(rosic::AcidSequencer::OFF);
        core.setVolume(-6.0);
    }
};

SpiceHost::SpiceHost(const VoiceDef& def, uint32_t)
    : fDef(def), fDefaults(def.numParams, 0.f), fValues(def.numParams), fEngine(new Engine())
{
    static_assert(kNumSlots <= 20, "fIx");
    for (uint32_t i = 0; i < def.numParams; ++i) {
        fDefaults[i] = float(def.params[i].def);
        fValues[i].store(fDefaults[i], std::memory_order_relaxed);
    }
    for (int s = 0; s < kNumSlots; ++s) fIx[s] = findSymbol(def, kSlotSymbols[s]);
    setSampleRate(48000.0);
    applyParams();
}

SpiceHost::~SpiceHost() = default;

void SpiceHost::setSampleRate(double hostRate)
{
    if (hostRate > 0.0) fSampleRate = hostRate;
    fEngine->core.setSampleRate(fSampleRate);
    resetTiming();
}

void SpiceHost::resetTiming()
{
    fEventHead = fEventCount = 0;
    fSustainPedal = false;
    std::memset(fSustained, 0, sizeof fSustained);
    std::memset(fHeld, 0, sizeof fHeld);
    fEngine->core.allNotesOff();
    fEngine->core.filter.reset();
    fEngine->core.setPitchBend(0.0);
}

void SpiceHost::setParam(uint32_t index, float value)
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

float SpiceHost::getParam(uint32_t index) const
{
    return index < fDef.numParams ? fValues[index].load(std::memory_order_relaxed) : 0.f;
}

float SpiceHost::defaultParam(uint32_t index) const { return index < fDef.numParams ? fDefaults[index] : 0.f; }

void SpiceHost::resetToDefaults()
{
    for (uint32_t i = 0; i < fDef.numParams; ++i) fValues[i].store(fDefaults[i], std::memory_order_relaxed);
}

int SpiceHost::paramInt(int index) const
{
    return index < 0 ? 0 : int(std::lround(fValues[uint32_t(index)].load(std::memory_order_relaxed)));
}

void SpiceHost::pushEvent(const Event& e)
{
    if (fEventCount >= kMaxEvents) return;
    fEvents[(fEventHead + fEventCount) % kMaxEvents] = e;
    ++fEventCount;
}

void SpiceHost::noteOn(uint32_t frameOffset, uint8_t note, uint8_t velocity)
{
    if (velocity == 0) { noteOff(frameOffset, note); return; }
    pushEvent({ frameOffset, EventKind::NoteOn, uint8_t(note & 0x7fu), uint8_t(velocity & 0x7fu), 0 });
}

void SpiceHost::noteOff(uint32_t frameOffset, uint8_t note)
{
    pushEvent({ frameOffset, EventKind::NoteOff, uint8_t(note & 0x7fu), 0, 0 });
}

void SpiceHost::pitchBend(uint32_t frameOffset, int32_t value)
{
    pushEvent({ frameOffset, EventKind::Bend, 0, 0, value });
}

void SpiceHost::controlChange(uint32_t frameOffset, uint8_t controller, uint8_t value)
{
    pushEvent({ frameOffset, EventKind::Cc, controller, value, 0 });
}

void SpiceHost::applyParams()
{
    auto& c = fEngine->core;
    auto& last = fEngine->last;

    const int tune = paramInt(fIx[sTune]);
    if (tune != last[sTune]) { c.setTuning(spice::tuneHz(tune)); last[sTune] = tune; }

    const int cutoff = paramInt(fIx[sCutoff]);
    if (cutoff != last[sCutoff]) { c.setCutoff(spice::cutoffHz(cutoff)); last[sCutoff] = cutoff; }

    const int reso = paramInt(fIx[sResonance]);
    if (reso != last[sResonance]) { c.setResonance(spice::resonancePct(reso)); last[sResonance] = reso; }

    const int envMod = paramInt(fIx[sEnvMod]);
    if (envMod != last[sEnvMod]) { c.setEnvMod(spice::envModPct(envMod)); last[sEnvMod] = envMod; }

    const int decay = paramInt(fIx[sDecay]);
    if (decay != last[sDecay]) { c.setDecay(spice::decayMs(decay)); last[sDecay] = decay; }

    const int accent = paramInt(fIx[sAccent]);
    if (accent != last[sAccent]) { c.setAccent(spice::accentPct(accent)); last[sAccent] = accent; }

    const int wave = paramInt(fIx[sWaveform]);
    if (wave != last[sWaveform]) { c.setWaveform(spice::waveformBlend(wave)); last[sWaveform] = wave; }

    const int fmode = std::clamp(paramInt(fIx[sFilterMode]), 0, 3);
    if (fmode != last[sFilterMode]) { c.filter.setMode(kFilterModes[fmode]); last[sFilterMode] = fmode; }

    const int slide = paramInt(fIx[sSlideTime]);
    if (slide != last[sSlideTime]) { c.setSlideTime(spice::slideMs(slide)); last[sSlideTime] = slide; }

    const int accDecay = paramInt(fIx[sAccentDecay]);
    if (accDecay != last[sAccentDecay]) { c.setAccentDecay(spice::accentDecayMs(accDecay)); last[sAccentDecay] = accDecay; }

    const int sustain = paramInt(fIx[sAmpSustain]);
    if (sustain != last[sAmpSustain]) { c.setAmpSustain(spice::ampSustainDb(sustain)); last[sAmpSustain] = sustain; }

    const int fbHpf = paramInt(fIx[sFeedbackHpf]);
    if (fbHpf != last[sFeedbackHpf]) { c.setFeedbackHighpass(spice::feedbackHpfHz(fbHpf)); last[sFeedbackHpf] = fbHpf; }

    const int sqDrive = paramInt(fIx[sSquareDrive]);
    if (sqDrive != last[sSquareDrive]) { c.setTanhShaperDrive(spice::squareDriveDb(sqDrive)); last[sSquareDrive] = sqDrive; }
}

void SpiceHost::applyEvent(const Event& e)
{
    auto& c = fEngine->core;
    switch (e.kind) {
    case EventKind::NoteOn: {
        const uint8_t n = e.a;
        const int accVel = std::clamp(paramInt(fIx[sAccentVel]), 1, 127);
        const int mappedVel = int(e.b) >= accVel ? 110 : 64;
        // Avoid stacking duplicate same-pitch entries if a host overlaps note-ons
        if (fHeld[n] || fSustained[n]) {
            c.noteOn(n, 0, 0.0);
        }
        fHeld[n] = true;
        fSustained[n] = false;
        c.noteOn(n, mappedVel, 0.0);
        break;
    }
    case EventKind::NoteOff: {
        const uint8_t n = e.a;
        fHeld[n] = false;
        if (fSustainPedal) {
            fSustained[n] = true;
        } else {
            fSustained[n] = false;
            c.noteOn(n, 0, 0.0);
        }
        break;
    }
    case EventKind::Bend: {
        const double semis = (double(e.value) / 8192.0) * 2.0;
        c.setPitchBend(semis);
        break;
    }
    case EventKind::Cc: {
        if (e.a == 64) { // sustain pedal
            const bool down = e.b >= 64;
            if (fSustainPedal && !down) {
                for (int n = 0; n < 128; ++n) {
                    if (fSustained[n] && !fHeld[n]) {
                        fSustained[n] = false;
                        c.noteOn(n, 0, 0.0);
                    }
                }
            }
            fSustainPedal = down;
        } else if (e.a == 120 || e.a == 123) { // All Sound Off / All Notes Off
            fSustainPedal = false;
            std::memset(fSustained, 0, sizeof fSustained);
            std::memset(fHeld, 0, sizeof fHeld);
            c.allNotesOff();
        }
        break;
    }
    }
}

void SpiceHost::process(const float*, const float*, float* outL, float* outR, uint32_t frames)
{
    applyParams();
    auto& c = fEngine->core;

    for (uint32_t i = 0; i < frames; ++i) {
        while (fEventCount > 0 && fEvents[fEventHead].frame <= i) {
            applyEvent(fEvents[fEventHead]);
            fEventHead = (fEventHead + 1) % kMaxEvents;
            --fEventCount;
        }

        double s = c.getSample();
        if (!std::isfinite(s)) {
            c.filter.reset();
            s = 0.0;
        } else if (std::fabs(s) < 1e-24) {
            s = 0.0;
        } else {
            s = std::clamp(s, -4.0, 4.0);
        }
        const float out = float(s);
        outL[i] = out;
        outR[i] = out;
    }

    // Drain any events queued past block end so frame counters never go stale
    while (fEventCount > 0) {
        applyEvent(fEvents[fEventHead]);
        fEventHead = (fEventHead + 1) % kMaxEvents;
        --fEventCount;
    }
}

} // namespace maquina
