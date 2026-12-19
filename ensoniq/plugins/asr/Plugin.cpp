// Plugin.cpp - Maquina ASR (Ensoniq ASR-10) DPF plugin.
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPluginInfo.h"
#include "DistrhoPlugin.hpp"
#include "AsrParams.hpp"
#include "EnsoniqHost.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

#if DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS
struct ClapRemotePage {
    const char* name;
    const char* symbols[8];
};

const ClapRemotePage* d_clapRemotePages(uint32_t* count)
{
    static const ClapRemotePage kPages[3] = {
        {
            "Main / Mix",
            { "volume", "input_level", "patch_select", "track",
              "data_entry", "fx_bypass", "aux_split", "fast_disk" }
        },
        {
            "Panel / Nav",
            { "btn_load", "btn_edit", "btn_command", "btn_effects",
              "btn_left", "btn_right", "btn_up", "btn_down" }
        },
        {
            "Actions / Sys",
            { "btn_yes", "btn_no", "btn_play", "btn_stop",
              "btn_rec", "btn_sample", "auto_sleep", "btn_reset" }
        },
    };
    if (count) *count = 3;
    return kPages;
}
#endif

using namespace maquina::ensoniq;

class MaquinaAsrPlugin final : public Plugin {
public:
    MaquinaAsrPlugin()
        : Plugin(kParamCount, 0, kStateCount)
    {
        std::memset(fParams, 0, sizeof(fParams));
        fParams[kParamVolume]      = 98.0f;
        fParams[kParamInputLevel]  = 66.7f; // 0 dB unity
        fParams[kParamPatchSelect] = 0.0f;
        fParams[kParamTrack]       = 1.0f;
        fParams[kParamDataEntry]   = 50.0f;
        fParams[kParamFxBypass]    = 0.0f;
        fParams[kParamAuxSplit]    = 0.0f;
        fParams[kParamFastDisk]    = 1.0f;
        fParams[kParamAutoSleep]   = 1.0f;

        fMidiInScratch.reserve(512);
        fMidiOutRaw.reserve(256);

        fHost.boot(getSampleRate());
        applyAllContinuousParams();
    }

    ~MaquinaAsrPlugin() override
    {
        fHost.saveFloppy();
    }

    EnsoniqHost& asrHost() noexcept { return fHost; }

protected:
    const char* getLabel() const noexcept override { return DISTRHO_PLUGIN_LABEL; }
    const char* getDescription() const override { return "Ensoniq ASR-10 hardware-level sampler and ES5510 effects workstation."; }
    const char* getMaker() const noexcept override { return DISTRHO_PLUGIN_BRAND; }
    const char* getHomePage() const override { return "https://github.com/biontz/maquina"; }
    const char* getLicense() const noexcept override { return "GPL-3.0-only"; }
    uint32_t getVersion() const noexcept override { return d_version(0, 1, 0); }
    int64_t getUniqueId() const noexcept override { return d_cconst('M', 'a', 's', 'r'); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override
    {
        if (input) {
            port.groupId = 3;
            port.name    = (index == 0) ? "Sampling In L" : "Sampling In R";
            port.symbol  = (index == 0) ? "in_l" : "in_r";
            return;
        }
        static const char* kOutNames[8] = {
            "Main L", "Main R",
            "AUX 1 L", "AUX 1 R",
            "AUX 2 L", "AUX 2 R",
            "AUX 3 L", "AUX 3 R"
        };
        static const char* kOutSyms[8] = {
            "out_l", "out_r",
            "aux1_l", "aux1_r",
            "aux2_l", "aux2_r",
            "aux3_l", "aux3_r"
        };
        if (index < 8) {
            port.groupId = 4 + (index / 2);
            port.name    = kOutNames[index];
            port.symbol  = kOutSyms[index];
        }
    }

    void initPortGroup(uint32_t groupId, PortGroup& group) override
    {
        static const char* kGroupNames[8] = {
            "Main / Mix", "Panel / Nav", "Actions / Sys",
            "Sampling In", "Main Out", "AUX 1", "AUX 2", "AUX 3"
        };
        static const char* kGroupSyms[8] = {
            "main_mix", "panel_nav", "actions_sys",
            "sampling_in", "main_out", "aux_1", "aux_2", "aux_3"
        };
        if (groupId < 8) {
            group.name   = kGroupNames[groupId];
            group.symbol = kGroupSyms[groupId];
        }
    }

    void initParameter(uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        auto makeTrigger = [&](const char* sym, const char* name, uint32_t grp) {
            p.symbol = sym;
            p.name   = name;
            p.groupId = grp;
            p.hints  = kParameterIsAutomatable | kParameterIsBoolean | kParameterIsTrigger;
            p.ranges = ParameterRanges(0.0f, 0.0f, 1.0f);
        };
        auto makeToggle = [&](const char* sym, const char* name, float def, uint32_t grp) {
            p.symbol = sym;
            p.name   = name;
            p.groupId = grp;
            p.hints  = kParameterIsAutomatable | kParameterIsBoolean;
            p.ranges = ParameterRanges(def, 0.0f, 1.0f);
        };

        switch (index) {
        case kParamVolume:
            p.symbol = "volume"; p.name = "Volume"; p.unit = "%"; p.groupId = 0;
            p.ranges = ParameterRanges(98.0f, 0.0f, 100.0f);
            break;
        case kParamInputLevel:
            p.symbol = "input_level"; p.name = "Input Level"; p.unit = "%"; p.groupId = 0;
            p.ranges = ParameterRanges(66.7f, 0.0f, 100.0f);
            break;
        case kParamPatchSelect: {
            p.symbol = "patch_select"; p.name = "Patch Select"; p.groupId = 0;
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.ranges = ParameterRanges(0.0f, 0.0f, 3.0f);
            p.enumValues.count = 4;
            p.enumValues.restrictedMode = true;
            ParameterEnumerationValue* const ev = new ParameterEnumerationValue[4];
            ev[0] = ParameterEnumerationValue(0.0f, "OO");
            ev[1] = ParameterEnumerationValue(1.0f, "XO");
            ev[2] = ParameterEnumerationValue(2.0f, "OX");
            ev[3] = ParameterEnumerationValue(3.0f, "XX");
            p.enumValues.values = ev;
            break;
        }
        case kParamTrack:
            p.symbol = "track"; p.name = "Track"; p.groupId = 0;
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.ranges = ParameterRanges(1.0f, 1.0f, 8.0f);
            break;
        case kParamDataEntry:
            p.symbol = "data_entry"; p.name = "Data Entry"; p.unit = "%"; p.groupId = 0;
            p.ranges = ParameterRanges(50.0f, 0.0f, 100.0f);
            break;
        case kParamFxBypass:
            makeToggle("fx_bypass", "FX Bypass", 0.0f, 0);
            break;
        case kParamAuxSplit: {
            p.symbol = "aux_split"; p.name = "AUX Outputs"; p.groupId = 0;
            p.hints = kParameterIsAutomatable | kParameterIsInteger;
            p.ranges = ParameterRanges(0.0f, 0.0f, 1.0f);
            p.enumValues.count = 2;
            p.enumValues.restrictedMode = true;
            ParameterEnumerationValue* const ev = new ParameterEnumerationValue[2];
            ev[0] = ParameterEnumerationValue(0.0f, "Main Mix");
            ev[1] = ParameterEnumerationValue(1.0f, "Split AUX 1-3");
            p.enumValues.values = ev;
            break;
        }
        case kParamFastDisk:
            makeToggle("fast_disk", "Fast Disk", 1.0f, 0);
            break;

        // Page 2: Panel Mode / Navigation
        case kParamBtnLoad:    makeTrigger("btn_load",    "Load",         1); break;
        case kParamBtnEdit:    makeTrigger("btn_edit",    "Edit",         1); break;
        case kParamBtnCommand: makeTrigger("btn_command", "Command",      1); break;
        case kParamBtnEffects: makeTrigger("btn_effects", "Effects",      1); break;
        case kParamBtnLeft:    makeTrigger("btn_left",    "Cursor Left",  1); break;
        case kParamBtnRight:   makeTrigger("btn_right",   "Cursor Right", 1); break;
        case kParamBtnUp:      makeTrigger("btn_up",      "Value Up",     1); break;
        case kParamBtnDown:    makeTrigger("btn_down",    "Value Down",   1); break;

        // Page 3: Actions / Transport / System
        case kParamBtnYes:     makeTrigger("btn_yes",     "Enter / Yes",  2); break;
        case kParamBtnNo:      makeTrigger("btn_no",      "Cancel / No",  2); break;
        case kParamBtnPlay:    makeTrigger("btn_play",    "Seq Play",     2); break;
        case kParamBtnStop:    makeTrigger("btn_stop",    "Seq Stop",     2); break;
        case kParamBtnRec:     makeTrigger("btn_rec",     "Seq Record",   2); break;
        case kParamBtnSample:  makeTrigger("btn_sample",  "Sample",       2); break;
        case kParamAutoSleep:  makeToggle("auto_sleep",   "Auto-Sleep",   1.0f, 2); break;
        case kParamBtnReset:   makeTrigger("btn_reset",   "Power Reset",  2); break;
        default: break;
        }
    }

    void initState(uint32_t index, State& state) override
    {
        if (index == kStateDisk) {
            state.key = "disk";
            state.label = "Floppy / EFE / State";
            state.description = "Ensoniq floppy image (.img/.ede/.eda/.hfe), instrument (.efe/.efa), SCSI image (.iso), or saved state (.asrstate).";
            state.defaultValue = "";
            state.hints = kStateIsHostReadable | kStateIsFilenamePath;
        } else if (index == kStateMachine) {
            state.key = "machine_state";
            state.label = "ASR-10 Machine State";
            state.description = "Compressed full RAM/CPU/OS snapshot of the Ensoniq ASR-10.";
            state.defaultValue = "";
            state.hints = kStateIsBase64Blob;
        }
    }

    float getParameterValue(uint32_t index) const override
    {
        return index < kParamCount ? fParams[index] : 0.0f;
    }

    void setParameterValue(uint32_t index, float value) override
    {
        if (index >= kParamCount) return;
        const float prev = fParams[index];
        fParams[index] = value;

        switch (index) {
        case kParamVolume:
            fHost.setVolume(value * 0.01f);
            break;
        case kParamInputLevel:
            fHost.setInputLevel(value * 0.01f);
            break;
        case kParamPatchSelect:
            fHost.setPatchSelect(static_cast<int>(std::lround(value)));
            break;
        case kParamTrack: {
            const int prevT = static_cast<int>(std::lround(prev));
            const int curT  = static_cast<int>(std::lround(value));
            if (curT != prevT && curT >= 1 && curT <= 8)
                fHost.selectTrack(curT);
            break;
        }
        case kParamDataEntry:
            fHost.setDataEntry(value * 0.01f);
            break;
        case kParamFxBypass:
            fHost.setFxBypass(value >= 0.5f);
            break;
        case kParamAuxSplit:
            break;
        case kParamFastDisk:
            fHost.setFastDisk(value >= 0.5f);
            break;
        case kParamAutoSleep:
            fHost.setAutoSleep(value >= 0.5f);
            break;
        default: {
            // Momentary panel triggers: fire on rising edge.
            if (prev < 0.5f && value >= 0.5f) {
                switch (index) {
                case kParamBtnLoad:    fHost.tapButton(Btn::kLoad);    break;
                case kParamBtnEdit:    fHost.tapButton(Btn::kEdit);    break;
                case kParamBtnCommand: fHost.tapButton(Btn::kCommand); break;
                case kParamBtnEffects: fHost.tapButton(Btn::kEffects); break;
                case kParamBtnLeft:    fHost.tapButton(Btn::kLeft);    break;
                case kParamBtnRight:   fHost.tapButton(Btn::kRight);   break;
                case kParamBtnUp:      fHost.tapButton(Btn::kUp);      break;
                case kParamBtnDown:    fHost.tapButton(Btn::kDown);    break;
                case kParamBtnYes:     fHost.tapButton(Btn::kEnter);   break;
                case kParamBtnNo:      fHost.tapButton(Btn::kCancel);  break;
                case kParamBtnPlay:    fHost.tapButton(Btn::kPlay);    break;
                case kParamBtnStop:    fHost.tapButton(Btn::kStop);    break;
                case kParamBtnRec:     fHost.tapButton(Btn::kRecord);  break;
                case kParamBtnSample:  fHost.tapButton(Btn::kSample);  break;
                case kParamBtnReset:   fHost.powerReset(false);        break;
                default: break;
                }
            }
            break;
        }
        }
    }

    String getState(const char* key) const override
    {
        if (!key) return String();
        if (std::strcmp(key, "disk") == 0) {
            return String(fHost.currentDiskPath().c_str());
        }
        if (std::strcmp(key, "machine_state") == 0) {
            // const_cast safe: saveMachineState() only locks and serializes machine RAM/regs.
            const auto raw = const_cast<EnsoniqHost&>(fHost).saveMachineState();
            if (raw.empty()) return String();
            const std::string b64 = EnsoniqHost::base64Encode(raw);
            return String(b64.c_str());
        }
        return String();
    }

    void setState(const char* key, const char* value) override
    {
        if (!key || !value) return;
        if (std::strcmp(key, "disk") == 0) {
            if (value[0] != '\0')
                fHost.loadFile(value);
            return;
        }
        if (std::strcmp(key, "machine_state") == 0) {
            if (value[0] == '\0') return;
            const auto raw = EnsoniqHost::base64Decode(value);
            if (!raw.empty())
                fHost.loadMachineState(raw);
        }
    }

    void sampleRateChanged(double newSampleRate) override
    {
        fHost.setSampleRate(newSampleRate);
    }

    void deactivate() override
    {
        fHost.saveFloppy();
    }

    void run(const float** inputs, float** outputs, uint32_t frames,
             const DISTRHO::MidiEvent* midiEvents, uint32_t midiEventCount) override
    {
        fMidiInScratch.clear();
        for (uint32_t i = 0; i < midiEventCount; ++i) {
            const auto& e = midiEvents[i];
            if (e.size == 0 || e.size > 3) continue;
            maquina::ensoniq::MidiEvent me{};
            me.frame = e.frame;
            me.size = static_cast<uint8_t>(e.size);
            std::memcpy(me.data, e.data, e.size);
            fMidiInScratch.push_back(me);
        }

        const float* inL = inputs ? inputs[0] : nullptr;
        const float* inR = inputs ? inputs[1] : nullptr;
        const bool auxSplit = fParams[kParamAuxSplit] >= 0.5f;

        fHost.process(outputs, DISTRHO_PLUGIN_NUM_OUTPUTS,
                      inL, inR, frames,
                      fMidiInScratch.data(), static_cast<uint32_t>(fMidiInScratch.size()),
                      auxSplit);

        // Emit MIDI Out messages generated by the ASR-10 sequencer/OS.
        fHost.takeMidiOut(fMidiOutRaw);
        for (uint8_t b : fMidiOutRaw)
            feedMidiOutByte(b);
    }

private:
    void applyAllContinuousParams()
    {
        fHost.setVolume(fParams[kParamVolume] * 0.01f);
        fHost.setInputLevel(fParams[kParamInputLevel] * 0.01f);
        fHost.setPatchSelect(static_cast<int>(std::lround(fParams[kParamPatchSelect])));
        fHost.setDataEntry(fParams[kParamDataEntry] * 0.01f);
        fHost.setFxBypass(fParams[kParamFxBypass] >= 0.5f);
        fHost.setFastDisk(fParams[kParamFastDisk] >= 0.5f);
        fHost.setAutoSleep(fParams[kParamAutoSleep] >= 0.5f);
    }

    static int midiMsgLen(uint8_t status)
    {
        if (status >= 0xf8) return 1;
        switch (status & 0xf0) {
        case 0x80: case 0x90: case 0xa0: case 0xb0: case 0xe0: return 3;
        case 0xc0: case 0xd0: return 2;
        default: break;
        }
        if (status == 0xf1 || status == 0xf3) return 2;
        if (status == 0xf2) return 3;
        if (status == 0xf6) return 1;
        return 0; // SysEx or undefined
    }

    void feedMidiOutByte(uint8_t b)
    {
        if (b >= 0xf8) {
            DISTRHO::MidiEvent ev{};
            ev.frame = 0; ev.size = 1; ev.data[0] = b;
            writeMidiEvent(ev);
            return;
        }
        if (b & 0x80) {
            if (b == 0xf0) { fInSysex = true; fMidiRunStatus = 0; fMidiOutLen = 0; return; }
            if (b == 0xf7) { fInSysex = false; return; }
            fInSysex = false;
            fMidiOutNeed = midiMsgLen(b);
            if (fMidiOutNeed == 1) {
                DISTRHO::MidiEvent ev{};
                ev.frame = 0; ev.size = 1; ev.data[0] = b;
                writeMidiEvent(ev);
                fMidiOutNeed = 0;
                return;
            }
            fMidiRunStatus = (b < 0xf0) ? b : 0;
            fMidiOutBuf[0] = b;
            fMidiOutLen = 1;
            return;
        }
        if (fInSysex) return;
        if (fMidiOutLen == 0) {
            if (!fMidiRunStatus) return;
            fMidiOutBuf[0] = fMidiRunStatus;
            fMidiOutNeed = midiMsgLen(fMidiRunStatus);
            fMidiOutLen = 1;
        }
        if (fMidiOutLen < 3)
            fMidiOutBuf[fMidiOutLen++] = b;
        if (fMidiOutNeed > 0 && fMidiOutLen >= fMidiOutNeed) {
            DISTRHO::MidiEvent ev{};
            ev.frame = 0;
            ev.size = static_cast<uint32_t>(fMidiOutNeed);
            std::memcpy(ev.data, fMidiOutBuf, ev.size);
            writeMidiEvent(ev);
            fMidiOutLen = 0;
        }
    }

    EnsoniqHost fHost;
    float fParams[kParamCount];
    std::vector<maquina::ensoniq::MidiEvent> fMidiInScratch;
    std::vector<uint8_t> fMidiOutRaw;
    uint8_t fMidiRunStatus = 0;
    uint8_t fMidiOutBuf[3] = {};
    int fMidiOutLen = 0;
    int fMidiOutNeed = 0;
    bool fInSysex = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MaquinaAsrPlugin)
};

Plugin* createPlugin()
{
    return new MaquinaAsrPlugin();
}

END_NAMESPACE_DISTRHO

namespace maquina {
namespace ensoniq {

EnsoniqHost* getAsrHostFromPluginPtr(void* pluginInstancePtr) noexcept
{
    if (!pluginInstancePtr)
        return nullptr;
    auto* plugin = static_cast<DISTRHO::MaquinaAsrPlugin*>(
        static_cast<DISTRHO::Plugin*>(pluginInstancePtr));
    return &plugin->asrHost();
}

} // namespace ensoniq
} // namespace maquina
