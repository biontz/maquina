// Maquina CV Voice - a monophonic MIDI-to-CV voice for Expert Sleepers ES-3 /
// ES-5 / ESX-8CV / ESX-8GT sockets (through Maquina ES Out): 1 V/oct pitch with
// glide, gate, trigger, velocity and two mod CVs.
//
// Parameter pages of 8 (Push / remote pages): Outputs, Glide & tuning, Mod A/B,
// then bend, velocity range, trigger length and the readouts.
//
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPlugin.hpp"

#include "../PluginParams.hpp"
#include "CvBus.hpp"
#include "CvSettings.hpp"
#include "CvVoiceEngine.hpp"

#include <string>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Param {
    pPitchOut, pGateOut, pTrigOut, pVelOut, pModAOut, pModBOut, pChannel, pPriority,
    pGlideMode, pGlideShape, pGlideTime, pRetrigger, pRootNote, pTranspose, pSemitone, pFine,
    pModASource, pModACc, pModARange, pModASlew, pModBSource, pModBCc, pModBRange, pModBSlew,
    pBendRange, pVelRange, pTrigLength, pPitchVolts, pGate, pConflicts,
    pCount
};

static const ParameterEnumerationValue kChannelMenu[] = {
    {0, "Omni"}, {1, "1"}, {2, "2"}, {3, "3"}, {4, "4"}, {5, "5"}, {6, "6"}, {7, "7"}, {8, "8"},
    {9, "9"}, {10, "10"}, {11, "11"}, {12, "12"}, {13, "13"}, {14, "14"}, {15, "15"}, {16, "16"}};
static const ParameterEnumerationValue kPriorityMenu[] = {{0, "Last"}, {1, "Low"}, {2, "High"}};
static const ParameterEnumerationValue kGlideModeMenu[] = {{0, "Off"}, {1, "Always"}, {2, "Legato"}};
static const ParameterEnumerationValue kGlideShapeMenu[] = {{0, "Linear"}, {1, "Exponential"}};
static const ParameterEnumerationValue kModSourceMenu[] = {{0, "Mod Wheel"}, {1, "Aftertouch"}, {2, "Pitch Bend"}, {3, "Velocity"}, {4, "CC"}};

static const ParamDef kDefs[pCount] = {
    {"Pitch Out", "pitch_out", kPkSocket, 0, kNumSockets - 1, float(kEsx8CvFirst)},
    {"Gate Out", "gate_out", kPkSocket, 0, kNumSockets - 1, float(kEs5GateFirst)},
    {"Trigger Out", "trig_out", kPkSocket, 0, kNumSockets - 1, 0},
    {"Velocity Out", "vel_out", kPkSocket, 0, kNumSockets - 1, 0},
    {"Mod A Out", "mod_a_out", kPkSocket, 0, kNumSockets - 1, 0},
    {"Mod B Out", "mod_b_out", kPkSocket, 0, kNumSockets - 1, 0},
    {"Channel", "channel", kPkMenu, 0, 16, 0, "", kChannelMenu},
    {"Priority", "priority", kPkMenu, 0, 2, 0, "", kPriorityMenu},
    {"Glide Mode", "glide_mode", kPkMenu, 0, 2, 0, "", kGlideModeMenu},
    {"Glide Shape", "glide_shape", kPkMenu, 0, 1, 0, "", kGlideShapeMenu},
    {"Glide Time", "glide_time", kPkFloat, 1, 5000, 100, "ms", nullptr, true},
    {"Retrigger", "retrigger", kPkBool, 0, 1, 1},
    {"Root Note", "root_note", kPkInt, 0, 127, 48},
    {"Transpose", "transpose", kPkInt, -4, 4, 0, "oct"},
    {"Semitone", "semitone", kPkInt, -12, 12, 0, "st"},
    {"Fine", "fine", kPkFloat, -100, 100, 0, "ct"},
    {"Mod A Source", "mod_a_source", kPkMenu, 0, 4, 0, "", kModSourceMenu},
    {"Mod A CC", "mod_a_cc", kPkInt, 0, 127, 1},
    {"Mod A Range", "mod_a_range", kPkRange, 0, kNumMacroRanges - 1, 0},
    {"Mod A Slew", "mod_a_slew", kPkFloat, 0, 5000, 0, "ms"},
    {"Mod B Source", "mod_b_source", kPkMenu, 0, 4, 1, "", kModSourceMenu},
    {"Mod B CC", "mod_b_cc", kPkInt, 0, 127, 74},
    {"Mod B Range", "mod_b_range", kPkRange, 0, kNumMacroRanges - 1, 0},
    {"Mod B Slew", "mod_b_slew", kPkFloat, 0, 5000, 0, "ms"},
    {"Bend Range", "bend_range", kPkInt, 0, 24, 2, "st"},
    {"Velocity Range", "vel_range", kPkRange, 0, kNumMacroRanges - 1, 0},
    {"Trigger Length", "trig_length", kPkFloat, 1, 50, 5, "ms"},
    {"Pitch", "pitch_volts", kPkOutFloat, -10, 10, 0, "V"},
    {"Gate", "gate", kPkOutInt, 0, 1, 0},
    {"Conflicts", "conflicts", kPkOutInt, 0, 1000000, 0},
};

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

    void initParameter(uint32_t index, Parameter &p) override { fillParameter(kDefs[index], p); }

    float getParameterValue(uint32_t index) const override
    {
        switch (index) {
        case pPitchVolts: return fEngine.lastPitchVolts();
        case pGate: return fEngine.gate() ? 1.f : 0.f;
        case pConflicts: return float(fBus.conflicts());
        default: return fValues[index];
        }
    }

    void setParameterValue(uint32_t index, float v) override
    {
        if (index >= pPitchVolts) return;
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
        default: break;
        }
    }

    CvBus fBus;
    CvVoiceEngine fEngine;
    float fValues[pCount] = {};

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvVoicePlugin)
};

Plugin *createPlugin() { return new CvVoicePlugin(); }

END_NAMESPACE_DISTRHO
