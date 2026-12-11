// Maquina CV Macro - 8 knobs, each sent as a CV (or gate) to an ES-3 / ES-5 /
// ESX-8CV / ESX-8GT socket of your choice, through Maquina ES Out.
//
// Modulate the knobs with anything that moves plugin parameters: Bitwig
// modulators, Ableton automation / macros / modulator devices, the Zynthian
// sequencer (MIDI learn, or set a knob's CC number and send that CC).
//
// Parameter order (banks of 8 on the Push / remote pages): Value 1-8,
// Output 1-8, Range 1-8, Slew 1-8, CC 1-8, then the Conflicts readout.
//
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPlugin.hpp"

#include "Params.hpp"

#include "CvBus.hpp"
#include "CvMacroEngine.hpp"

#include <string>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

class CvMacroPlugin : public Plugin {
public:
    CvMacroPlugin()
        : Plugin(kParamCount, 0, 0)
    {
        if (fBus.open() && fBus.registerWriter("CV Macro"))
            fBus.setWriterName("CV Macro " + std::to_string(fBus.writerId() + 1));
    }

protected:
    const char *getLabel() const override { return DISTRHO_PLUGIN_LABEL; }
    const char *getDescription() const override
    {
        return "8 modulatable knobs sent as CV or gates to Expert Sleepers ES-3 / ES-5 / ESX-8CV / ESX-8GT sockets (needs Maquina ES Out).";
    }
    const char *getMaker() const override { return "Maquina"; }
    const char *getHomePage() const override { return "https://github.com/biontz/drum02"; }
    const char *getLicense() const override { return "GPL-3.0-only"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initParameter(uint32_t index, Parameter &p) override
    {
        fillParameter(paramDef(index), p);
        if (index / kMacroChannels == kCc && index < kParamConflicts) {
            static ParameterEnumerationValue off[] = {{0, "Off"}};
            p.enumValues.count = 1;
            p.enumValues.restrictedMode = false;
            p.enumValues.values = off;
            p.enumValues.deleteLater = false;
        }
    }

    float getParameterValue(uint32_t index) const override
    {
        if (index == kParamConflicts) return float(fBus.conflicts());
        const MacroChannel &c = fEngine.ch[index % kMacroChannels];
        switch (index / kMacroChannels) {
        case kValue: return c.value;
        case kOutput: return float(c.socket);
        case kRange: return float(int(c.range));
        case kSlew: return c.slewMs;
        case kCc: return float(c.cc);
        }
        return 0.f;
    }

    void setParameterValue(uint32_t index, float v) override
    {
        if (index >= kParamConflicts) return;
        MacroChannel &c = fEngine.ch[index % kMacroChannels];
        const int iv = int(v + 0.5f);
        switch (index / kMacroChannels) {
        case kValue: c.value = v < 0.f ? 0.f : v > 1.f ? 1.f : v; break;
        case kOutput: c.socket = iv < 0 || iv >= kNumSockets ? kSocketOff : iv; break;
        case kRange: c.range = MacroRange(iv < 0 || iv >= kNumMacroRanges ? 0 : iv); break;
        case kSlew: c.slewMs = v < 0.f ? 0.f : v; break;
        case kCc: c.cc = iv < 0 || iv > 119 ? 0 : iv; break;
        }
    }

    void activate() override { fEngine.reset(); }

    void run(const float **, float **outputs, uint32_t frames, const MidiEvent *midi, uint32_t midiCount) override
    {
        for (uint32_t i = 0; i < midiCount; ++i) {
            const MidiEvent &e = midi[i];
            if (e.size == 3 && (e.data[0] & 0xf0) == 0xb0) {
                bool changed[kMacroChannels];
                fEngine.midiCc(e.data[1], e.data[2], changed);
            }
        }
        fEngine.process(fBus, frames, getSampleRate());
        for (uint32_t i = 0; i < frames; ++i) outputs[0][i] = outputs[1][i] = 0.f;
    }

private:
    CvBus fBus;
    CvMacroEngine fEngine;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvMacroPlugin)
};

Plugin *createPlugin() { return new CvMacroPlugin(); }

END_NAMESPACE_DISTRHO
