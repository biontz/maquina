// Maquina CV Clock - 4 clock outputs plus Reset and Run gates for Expert
// Sleepers ES-3 / ES-5 / ESX-8CV / ESX-8GT sockets (through Maquina ES Out),
// locked to the host transport or running on its own tempo.
//
// Parameter pages of 8 (Push / remote pages): Out 1-4 + Rate 1-4,
// Width 1-4 + Swing 1-4, Shift 1-4 + Source/BPM/Run/Reset on Jump,
// then Reset Out, Run Out and the readouts.
//
// Host position is read in beats, taken as quarter notes (right for CLAP in any
// time signature, and for every host in x/4).
//
// SPDX-License-Identifier: GPL-3.0-only

#include "DistrhoPlugin.hpp"

#include "Params.hpp"
#include "CvBus.hpp"
#include "CvClockEngine.hpp"
#include "CvSettings.hpp"

#include <string>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

class CvClockPlugin : public Plugin {
public:
    CvClockPlugin()
        : Plugin(pCount, 0, 0)
    {
        for (uint32_t i = 0; i < pCount; ++i) {
            fValues[i] = paramDef(i).def;
            apply(i);
        }
        fEngine.s.cvGateVolts = loadSettings().cvGateVolts;
        fEngine.reset();
        if (fBus.open() && fBus.registerWriter("CV Clock"))
            fBus.setWriterName("CV Clock " + std::to_string(fBus.writerId() + 1));
    }

protected:
    const char *getLabel() const override { return DISTRHO_PLUGIN_LABEL; }
    const char *getDescription() const override
    {
        return "4 clock outputs (bars to 48 ppqn, triplets, width, swing, shift) plus Reset and Run gates, synced to the host or free-running, on Expert Sleepers ES-3 / ES-5 / ESX-8CV / ESX-8GT sockets (needs Maquina ES Out).";
    }
    const char *getMaker() const override { return "Maquina"; }
    const char *getHomePage() const override { return "https://github.com/biontz/drum02"; }
    const char *getLicense() const override { return "GPL-3.0-only"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }

    void initParameter(uint32_t index, Parameter &p) override
    {
        fillParameter(paramDef(index), p);
        p.groupId = paramGroup(index);
    }

    void initPortGroup(uint32_t groupId, PortGroup &g) override { fillPortGroup(kGroups, kNumGroups, groupId, g); }

    float getParameterValue(uint32_t index) const override
    {
        if (index == pBpmUsed) return fEngine.bpmUsed();
        if (index == pConflicts) return float(fBus.conflicts());
        if (index == pState) {
            int bits = 0;
            for (int i = 0; i < kClockOutputs; ++i) bits |= fEngine.clockState(i) ? 1 << i : 0;
            bits |= fEngine.resetState() ? 16 : 0;
            bits |= fEngine.running() ? 32 : 0;
            return float(bits);
        }
        return fValues[index];
    }

    void setParameterValue(uint32_t index, float v) override
    {
        if (index >= pBpmUsed) return;
        fValues[index] = v;
        apply(index);
    }

    void activate() override { fEngine.reset(); }

    void run(const float **, float **outputs, uint32_t frames, const MidiEvent *, uint32_t) override
    {
        const TimePosition &tp = getTimePosition();
        ClockTransport t;
        t.playing = tp.playing;
        t.bbtValid = tp.bbt.valid && tp.bbt.ticksPerBeat > 0.0 && tp.bbt.beatsPerBar > 0.f;
        if (t.bbtValid) {
            t.barQuarters = tp.bbt.beatsPerBar;
            t.quarters = double(tp.bbt.bar - 1) * tp.bbt.beatsPerBar + double(tp.bbt.beat - 1) + tp.bbt.tick / tp.bbt.ticksPerBeat;
            t.bpm = tp.bbt.beatsPerMinute;
        }
        fEngine.process(fBus, frames, getSampleRate(), t);
        for (uint32_t i = 0; i < frames; ++i) outputs[0][i] = outputs[1][i] = 0.f;
    }

private:
    void apply(uint32_t index)
    {
        ClockSettings &s = fEngine.s;
        const ParamDef d = paramDef(index);
        const float v = fValues[index];
        const int iv = clampInt(v, int(d.min), int(d.max));
        const float fv = clampFloat(v, d.min, d.max);
        const int i = int(index) % kClockOutputs;
        if (index < uint32_t(pRate1)) s.clk[i].socket = iv;
        else if (index < uint32_t(pWidth1)) s.clk[i].rate = ClockRate(iv);
        else if (index < uint32_t(pSwing1)) s.clk[i].width = fv;
        else if (index < uint32_t(pShift1)) s.clk[i].swing = fv;
        else if (index < uint32_t(pSource)) s.clk[i].shift = fv;
        else
            switch (index) {
            case pSource: s.source = ClockSource(iv); break;
            case pBpm: s.bpm = fv; break;
            case pRun: s.run = iv != 0; break;
            case pResetOnJump: s.resetOnJump = iv != 0; break;
            case pResetOut: s.resetOut = iv; break;
            case pRunOut: s.runOut = iv; break;
            default: break;
            }
    }

    CvBus fBus;
    CvClockEngine fEngine;
    float fValues[pCount] = {};

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CvClockPlugin)
};

Plugin *createPlugin() { return new CvClockPlugin(); }

#if DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS
// CLAP remote-controls pages (Bitwig): tools/pages.py CV_PAGES, generated by
// tools/gen_cv_pages.py; the hook and page struct come from patches/dpf/0002.
struct ClapRemotePage { const char *name; const char *symbols[8]; };
#include "../RemotePages.generated.hpp"

const ClapRemotePage *d_clapRemotePages(uint32_t *const count)
{
    *count = uint32_t(sizeof k_cv_clock_remote_pages / sizeof k_cv_clock_remote_pages[0]);
    return k_cv_clock_remote_pages;
}
#endif

END_NAMESPACE_DISTRHO
