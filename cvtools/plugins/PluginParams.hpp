// PluginParams.hpp - parameter helpers shared by the CV Tools DPF plugins: a
// table describing each parameter (name, range, menu) and the common menus
// (sockets, voltage ranges).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "DistrhoDetails.hpp" // Parameter, ParameterEnumerationValue (plugin and UI)

#include "CvSockets.hpp"

START_NAMESPACE_DISTRHO

// The Output menu: every socket by name (hosts cannot change a menu at run time,
// so all sockets are listed; ones your setup lacks stay silent).
inline ParameterEnumerationValue *cvSocketMenu()
{
    static ParameterEnumerationValue values[maquina::cv::kNumSockets];
    static bool init = false;
    if (!init) {
        for (int s = 0; s < maquina::cv::kNumSockets; ++s)
            values[s] = ParameterEnumerationValue(float(s), maquina::cv::socketName(s).c_str());
        init = true;
    }
    return values;
}

inline ParameterEnumerationValue *cvRangeMenu()
{
    static ParameterEnumerationValue v[] = {{0, "0..5 V"}, {1, "0..10 V"}, {2, "+-5 V"}, {3, "+-10 V"}, {4, "+-2.5 V"}, {5, "0..8 V"}};
    static_assert(sizeof v / sizeof v[0] == maquina::cv::kNumMacroRanges, "range menu");
    return v;
}

enum ParamKind { kPkFloat, kPkInt, kPkBool, kPkMenu, kPkSocket, kPkRange, kPkOutFloat, kPkOutInt };

struct ParamDef {
    const char *name;
    const char *symbol;
    ParamKind kind;
    float min, max, def;
    const char *unit = "";
    const ParameterEnumerationValue *menu = nullptr; // kPkMenu: max + 1 entries
    bool log = false;
};

inline void fillParameter(const ParamDef &d, Parameter &p)
{
    p.name = d.name;
    p.symbol = d.symbol;
    p.unit = d.unit;
    p.ranges = ParameterRanges(d.def, d.min, d.max);
    switch (d.kind) {
    case kPkFloat: p.hints = kParameterIsAutomatable | (d.log ? kParameterIsLogarithmic : 0); break;
    case kPkInt: p.hints = kParameterIsAutomatable | kParameterIsInteger; break;
    case kPkBool: p.hints = kParameterIsAutomatable | kParameterIsInteger | kParameterIsBoolean; break;
    case kPkMenu:
    case kPkSocket:
    case kPkRange:
        p.hints = kParameterIsAutomatable | kParameterIsInteger;
        p.enumValues.count = int(d.max - d.min) + 1;
        p.enumValues.restrictedMode = true;
        p.enumValues.values = const_cast<ParameterEnumerationValue *>(d.kind == kPkSocket ? cvSocketMenu() : d.kind == kPkRange ? cvRangeMenu() : d.menu);
        p.enumValues.deleteLater = false;
        break;
    case kPkOutFloat: p.hints = kParameterIsOutput; break;
    case kPkOutInt:
        p.hints = kParameterIsOutput | kParameterIsInteger;
        if (d.menu) {
            p.enumValues.count = int(d.max - d.min) + 1;
            p.enumValues.restrictedMode = true;
            p.enumValues.values = const_cast<ParameterEnumerationValue *>(d.menu);
            p.enumValues.deleteLater = false;
        }
        break;
    }
}

inline bool isOutputKind(ParamKind k) { return k == kPkOutFloat || k == kPkOutInt; }

// Port groups: each group is one page of up to 8 controls of tools/pages.py
// CV_PAGES (Machinista, Bitwig's CLAP pages, the Push on Zynthian), so
// Zynthian's screens of 4 come in pairs that a Push driver packs back into
// that page. Read-only readouts go in a last group (Status).
struct ParamGroupDef {
    const char *name;
    const char *symbol;
};

inline void fillPortGroup(const ParamGroupDef *groups, uint32_t count, uint32_t groupId, PortGroup &g)
{
    if (groupId >= count) return;
    g.name = groups[groupId].name;
    g.symbol = groups[groupId].symbol;
}

inline int clampInt(float v, int lo, int hi)
{
    const int i = int(v < 0.f ? v - 0.5f : v + 0.5f);
    return i < lo ? lo : i > hi ? hi : i;
}

inline float clampFloat(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

END_NAMESPACE_DISTRHO
