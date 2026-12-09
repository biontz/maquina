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

#include "CvBus.hpp"
#include "CvMacroEngine.hpp"

#include <string>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Group { kValue, kOutput, kRange, kSlew, kCc, kNumGroups };
constexpr uint32_t kParamConflicts = kNumGroups * kMacroChannels;
constexpr uint32_t kParamCount = kParamConflicts + 1;

// The Output menu: every socket by name (hosts cannot change a menu at run time,
// so all sockets are listed; ones your setup lacks stay silent).
static ParameterEnumerationValue *socketMenu()
{
    static ParameterEnumerationValue values[kNumSockets];
    static bool init = false;
    if (!init) {
        for (int s = 0; s < kNumSockets; ++s) values[s] = ParameterEnumerationValue(float(s), socketName(s).c_str());
        init = true;
    }
    return values;
}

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
        if (index == kParamConflicts) {
            p.hints = kParameterIsOutput | kParameterIsInteger;
            p.name = "Conflicts";
            p.symbol = "conflicts";
            p.ranges = ParameterRanges(0, 0, 1000000);
            return;
        }
        const int g = int(index) / kMacroChannels, i = int(index) % kMacroChannels;
        const String n(i + 1);
        switch (g) {
        case kValue:
            p.hints = kParameterIsAutomatable;
            p.name = String("Value ") + n;
            p.symbol = String("value_") + n;
            p.ranges = ParameterRanges(0.f, 0.f, 1.f);
            break;
        case kOutput:
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.name = String("Output ") + n;
            p.symbol = String("output_") + n;
            p.ranges = ParameterRanges(0, 0, kNumSockets - 1);
            p.enumValues.count = kNumSockets;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = socketMenu();
            p.enumValues.deleteLater = false;
            break;
        case kRange: {
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.name = String("Range ") + n;
            p.symbol = String("range_") + n;
            p.ranges = ParameterRanges(0, 0, kNumMacroRanges - 1);
            static ParameterEnumerationValue v[] = {{0, "0..5 V"}, {1, "0..10 V"}, {2, "+-5 V"}, {3, "+-10 V"}, {4, "+-2.5 V"}, {5, "0..8 V"}};
            p.enumValues.count = kNumMacroRanges;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = v;
            p.enumValues.deleteLater = false;
            break;
        }
        case kSlew:
            p.hints = kParameterIsAutomatable;
            p.name = String("Slew ") + n;
            p.symbol = String("slew_") + n;
            p.unit = "ms";
            p.ranges = ParameterRanges(0.f, 0.f, 5000.f);
            break;
        case kCc: {
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.name = String("CC ") + n;
            p.symbol = String("cc_") + n;
            p.ranges = ParameterRanges(0, 0, 119);
            static ParameterEnumerationValue off[] = {{0, "Off"}};
            p.enumValues.count = 1;
            p.enumValues.restrictedMode = false;
            p.enumValues.values = off;
            p.enumValues.deleteLater = false;
            break;
        }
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
