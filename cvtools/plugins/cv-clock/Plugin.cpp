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

#include "../PluginParams.hpp"
#include "CvBus.hpp"
#include "CvClockEngine.hpp"
#include "CvSettings.hpp"

#include <string>

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Param {
    pOut1, pRate1 = pOut1 + kClockOutputs, pWidth1 = pRate1 + kClockOutputs, pSwing1 = pWidth1 + kClockOutputs,
    pShift1 = pSwing1 + kClockOutputs, pSource = pShift1 + kClockOutputs, pBpm, pRun, pResetOnJump,
    pResetOut, pRunOut, pBpmUsed, pConflicts, pCount
};

static const ParameterEnumerationValue kRateMenu[] = {
    {0, "4 Bars"}, {1, "2 Bars"}, {2, "1 Bar"}, {3, "1/2"}, {4, "1/4"}, {5, "1/8"}, {6, "1/16"}, {7, "1/32"},
    {8, "1/4 T"}, {9, "1/8 T"}, {10, "1/16 T"}, {11, "24 ppqn"}, {12, "48 ppqn"}};
static_assert(sizeof kRateMenu / sizeof kRateMenu[0] == kNumClockRates, "rate menu");
static const ParameterEnumerationValue kSourceMenu[] = {{0, "Host"}, {1, "Internal"}};

static const ClockRate kDefaultRate[kClockOutputs] = {ClockRate::Sixteenth, ClockRate::Quarter, ClockRate::Bar1, ClockRate::Ppqn24};
static const int kDefaultOut[kClockOutputs] = {kEsx8GtFirst, kEsx8GtFirst + 1, kEsx8GtFirst + 2, kSocketOff};

static ParamDef paramDef(uint32_t index)
{
    static const char *const outNames[] = {"Clock 1 Out", "Clock 2 Out", "Clock 3 Out", "Clock 4 Out"};
    static const char *const outSyms[] = {"clock1_out", "clock2_out", "clock3_out", "clock4_out"};
    static const char *const rateNames[] = {"Rate 1", "Rate 2", "Rate 3", "Rate 4"};
    static const char *const rateSyms[] = {"rate1", "rate2", "rate3", "rate4"};
    static const char *const widthNames[] = {"Width 1", "Width 2", "Width 3", "Width 4"};
    static const char *const widthSyms[] = {"width1", "width2", "width3", "width4"};
    static const char *const swingNames[] = {"Swing 1", "Swing 2", "Swing 3", "Swing 4"};
    static const char *const swingSyms[] = {"swing1", "swing2", "swing3", "swing4"};
    static const char *const shiftNames[] = {"Shift 1", "Shift 2", "Shift 3", "Shift 4"};
    static const char *const shiftSyms[] = {"shift1", "shift2", "shift3", "shift4"};
    const int i = int(index) % kClockOutputs;
    if (index < uint32_t(pRate1)) return {outNames[i], outSyms[i], kPkSocket, 0, kNumSockets - 1, float(kDefaultOut[i])};
    if (index < uint32_t(pWidth1)) return {rateNames[i], rateSyms[i], kPkMenu, 0, kNumClockRates - 1, float(int(kDefaultRate[i])), "", kRateMenu};
    if (index < uint32_t(pSwing1)) return {widthNames[i], widthSyms[i], kPkFloat, 1, 99, 50, "%"};
    if (index < uint32_t(pShift1)) return {swingNames[i], swingSyms[i], kPkFloat, 50, 75, 50, "%"};
    if (index < uint32_t(pSource)) return {shiftNames[i], shiftSyms[i], kPkFloat, 0, 99, 0, "%"};
    switch (index) {
    case pSource: return {"Source", "source", kPkMenu, 0, 1, 0, "", kSourceMenu};
    case pBpm: return {"BPM", "bpm", kPkFloat, 20, 300, 120, "bpm"};
    case pRun: return {"Run", "run", kPkBool, 0, 1, 0};
    case pResetOnJump: return {"Reset on Jump", "reset_on_jump", kPkBool, 0, 1, 1};
    case pResetOut: return {"Reset Out", "reset_out", kPkSocket, 0, kNumSockets - 1, float(kEsx8GtFirst + 7)};
    case pRunOut: return {"Run Out", "run_out", kPkSocket, 0, kNumSockets - 1, 0};
    case pBpmUsed: return {"Tempo", "tempo", kPkOutFloat, 0, 1000, 120, "bpm"};
    default: return {"Conflicts", "conflicts", kPkOutInt, 0, 1000000, 0};
    }
}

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

    void initParameter(uint32_t index, Parameter &p) override { fillParameter(paramDef(index), p); }

    float getParameterValue(uint32_t index) const override
    {
        if (index == pBpmUsed) return fEngine.bpmUsed();
        if (index == pConflicts) return float(fBus.conflicts());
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

END_NAMESPACE_DISTRHO
