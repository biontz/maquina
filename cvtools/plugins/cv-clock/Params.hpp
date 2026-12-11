// Params.hpp - CV Clock parameters, shared by the plugin and its editor.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../PluginParams.hpp"
#include "CvClockEngine.hpp"

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Param {
    pOut1, pRate1 = pOut1 + kClockOutputs, pWidth1 = pRate1 + kClockOutputs, pSwing1 = pWidth1 + kClockOutputs,
    pShift1 = pSwing1 + kClockOutputs, pSource = pShift1 + kClockOutputs, pBpm, pRun, pResetOnJump,
    pResetOut, pRunOut, pBpmUsed, pConflicts,
    pState, // appended: bits 0-3 clocks, 4 reset, 5 running (panel LEDs)
    pCount
};

inline const ParameterEnumerationValue kRateMenu[] = {
    {0, "4 Bars"}, {1, "2 Bars"}, {2, "1 Bar"}, {3, "1/2"}, {4, "1/4"}, {5, "1/8"}, {6, "1/16"}, {7, "1/32"},
    {8, "1/4 T"}, {9, "1/8 T"}, {10, "1/16 T"}, {11, "24 ppqn"}, {12, "48 ppqn"}};
static_assert(sizeof kRateMenu / sizeof kRateMenu[0] == kNumClockRates, "rate menu");
inline const ParameterEnumerationValue kSourceMenu[] = {{0, "Host"}, {1, "Internal"}};

inline const ClockRate kDefaultRate[kClockOutputs] = {ClockRate::Sixteenth, ClockRate::Quarter, ClockRate::Bar1, ClockRate::Ppqn24};
inline const int kDefaultOut[kClockOutputs] = {kEsx8GtFirst, kEsx8GtFirst + 1, kEsx8GtFirst + 2, kSocketOff};

inline ParamDef paramDef(uint32_t index)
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
    case pState: return {"State", "state", kPkOutInt, 0, 63, 0};
    default: return {"Conflicts", "conflicts", kPkOutInt, 0, 1000000, 0};
    }
}

// Port groups = the pages of tools/pages.py CV_PAGES["cv_clock"].
enum GroupId { gTransport, gRates, gSwingShift, gOutputs, gStatus, kNumGroups };
inline const ParamGroupDef kGroups[kNumGroups] = {
    {"Transport", "transport"}, {"Rates", "rates"}, {"Swing / Shift", "swing_shift"}, {"Outputs", "outputs"}, {"Status", "status"}};

inline uint32_t paramGroup(uint32_t index)
{
    if (index < uint32_t(pRate1)) return gOutputs;
    if (index < uint32_t(pSwing1)) return gRates;   // rate, width
    if (index < uint32_t(pSource)) return gSwingShift;
    switch (index) {
    case pSource: case pBpm: case pRun: case pResetOnJump: return gTransport;
    case pResetOut: case pRunOut: return gOutputs;
    default: return gStatus; // readouts
    }
}

END_NAMESPACE_DISTRHO
