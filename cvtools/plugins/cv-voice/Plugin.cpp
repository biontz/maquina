// Maquina CV Voice - a monophonic MIDI-to-CV voice for Expert Sleepers ES-3 /
// ES-5 / ESX-8CV / ESX-8GT sockets (through Maquina ES Out): 1 V/oct pitch with
// glide, gate, trigger, velocity and two mod CVs.
//
// Parameter pages of 8 (Push / remote pages): Outputs, Glide & tuning, Mod A/B,
// then bend, velocity range, trigger length and the readouts; Env 1 / Env 2
// (appended later) after those.
//
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPlugin.hpp"

#include "Params.hpp"
#include "CvBus.hpp"
#include "CvSettings.hpp"
#include "CvVoiceEngine.hpp"

#include <string>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

class CvVoicePlugin : public Plugin {
public:
    CvVoicePlugin()
        : Plugin(pCount, 0, 0)
    {
        for (int i = 0; i < pCount; ++i) fValues[i] = kDefs[i].def;
        for (int i = 0; i < pCount; ++i) apply(uint32_t(i));
        fEngine.s.cvGateVolts = loadSettings().cvGateVolts;
        fEngine.setSampleRate(getSampleRate());
        fEngine.reset();
        if (fBus.open() && fBus.registerWriter("CV Voice"))
            fBus.setWriterName("CV Voice " + std::to_string(fBus.writerId() + 1));
    }

protected:
    const char *getLabel() const override { return DISTRHO_PLUGIN_LABEL; }
    const char *getDescription() const override
    {
        return "Monophonic MIDI to CV: 1 V/oct pitch with glide, gate, trigger, velocity and 2 mod CVs on Expert Sleepers ES-3 / ES-5 / ESX-8CV / ESX-8GT sockets (needs Maquina ES Out).";
    }
    const char *getMaker() const override { return "Maquina"; }
    const char *getHomePage() const override { return "https://github.com/biontz/drum02"; }
    const char *getLicense() const override { return "GPL-3.0-only"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initParameter(uint32_t index, Parameter &p) override
    {
        fillParameter(kDefs[index], p);
        p.groupId = paramGroup(index);
    }

    void initPortGroup(uint32_t groupId, PortGroup &g) override { fillPortGroup(kGroups, kNumGroups, groupId, g); }

    float getParameterValue(uint32_t index) const override
    {
        switch (index) {
        case pPitchVolts: return fEngine.lastPitchVolts();
        case pGate: return fEngine.gate() ? 1.f : 0.f;
        case pConflicts: return float(fBus.conflicts());
        case pEnv1Volts: return fEngine.envVolts(0);
        case pEnv2Volts: return fEngine.envVolts(1);
        default: return fValues[index];
        }
    }

    void setParameterValue(uint32_t index, float v) override
    {
        if (isOutput(index)) return;
        fValues[index] = v;
        apply(index);
    }

    void sampleRateChanged(double sr) override { fEngine.setSampleRate(sr); }

    void activate() override
    {
        fEngine.setSampleRate(getSampleRate());
        fEngine.reset();
    }

    void run(const float **, float **outputs, uint32_t frames, const MidiEvent *midi, uint32_t midiCount) override
    {
        for (uint32_t i = 0; i < midiCount; ++i) {
            const MidiEvent &e = midi[i];
            if (e.size <= MidiEvent::kDataSize) fEngine.midi(e.data, e.size);
        }
        fEngine.process(fBus, frames, getSampleRate());
        for (uint32_t i = 0; i < frames; ++i) outputs[0][i] = outputs[1][i] = 0.f;
    }

private:
    static bool isOutput(uint32_t index)
    {
        return index == pPitchVolts || index == pGate || index == pConflicts || index == pEnv1Volts || index == pEnv2Volts || index >= pCount;
    }

    void apply(uint32_t index)
    {
        VoiceSettings &s = fEngine.s;
        const ParamDef &d = kDefs[index];
        const float v = fValues[index];
        const int iv = clampInt(v, int(d.min), int(d.max));
        const float fv = clampFloat(v, d.min, d.max);
        switch (index) {
        case pPitchOut: s.pitchOut = iv; break;
        case pGateOut: s.gateOut = iv; break;
        case pTrigOut: s.trigOut = iv; break;
        case pVelOut: s.velOut = iv; break;
        case pModAOut: s.modOut[0] = iv; break;
        case pModBOut: s.modOut[1] = iv; break;
        case pChannel: s.channel = iv; break;
        case pPriority: s.priority = NotePriority(iv); break;
        case pGlideMode: s.glideMode = GlideMode(iv); break;
        case pGlideShape: s.glideShape = GlideShape(iv); break;
        case pGlideTime: s.glideMs = fv; break;
        case pRetrigger: s.retrigger = iv != 0; break;
        case pRootNote: s.rootNote = iv; break;
        case pTranspose: s.transposeOct = iv; break;
        case pSemitone: s.semitone = iv; break;
        case pFine: s.fineCents = fv; break;
        case pModASource: s.modSource[0] = ModSource(iv); break;
        case pModACc: s.modCc[0] = iv; break;
        case pModARange: s.modRange[0] = MacroRange(iv); break;
        case pModASlew: s.modSlewMs[0] = fv; break;
        case pModBSource: s.modSource[1] = ModSource(iv); break;
        case pModBCc: s.modCc[1] = iv; break;
        case pModBRange: s.modRange[1] = MacroRange(iv); break;
        case pModBSlew: s.modSlewMs[1] = fv; break;
        case pBendRange: s.bendRange = iv; break;
        case pVelRange: s.velRange = MacroRange(iv); break;
        case pTrigLength: s.trigMs = fv; break;
        case pEnv1Out: case pEnv2Out: s.envOut[index == pEnv2Out] = iv; break;
        case pEnv1Attack: case pEnv2Attack: s.env[index == pEnv2Attack].attackMs = fv; break;
        case pEnv1Decay: case pEnv2Decay: s.env[index == pEnv2Decay].decayMs = fv; break;
        case pEnv1Sustain: case pEnv2Sustain: s.env[index == pEnv2Sustain].sustain = fv * 0.01f; break;
        case pEnv1Release: case pEnv2Release: s.env[index == pEnv2Release].releaseMs = fv; break;
        case pEnv1Range: case pEnv2Range: s.envRange[index == pEnv2Range] = MacroRange(iv); break;
        case pEnv1Vel: case pEnv2Vel: s.envVel[index == pEnv2Vel] = fv * 0.01f; break;
        default: break;
        }
    }

    CvBus fBus;
    CvVoiceEngine fEngine;
    float fValues[pCount] = {};

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvVoicePlugin)
};

Plugin *createPlugin() { return new CvVoicePlugin(); }

#if DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS
// CLAP remote-controls pages (Bitwig): tools/pages.py CV_PAGES, generated by
// tools/gen_cv_pages.py; the hook and page struct come from patches/dpf/0002.
struct ClapRemotePage { const char *name; const char *symbols[8]; };
#include "../RemotePages.generated.hpp"

const ClapRemotePage *d_clapRemotePages(uint32_t *const count)
{
    *count = uint32_t(sizeof k_cv_voice_remote_pages / sizeof k_cv_voice_remote_pages[0]);
    return k_cv_voice_remote_pages;
}
#endif

END_NAMESPACE_DISTRHO
