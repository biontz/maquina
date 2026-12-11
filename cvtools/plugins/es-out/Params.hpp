// Params.hpp - ES Out parameters, shared by the plugin and its editor.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../PluginParams.hpp"
#include "EsOutEngine.hpp"

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Params {
    kParamPair,
    kParamTest,
    kParamTestVolts,
    // outputs (read-only)
    kParamRole,
    kParamFinderPair,
    kParamWriters,
    kParamStatus,
    kParamCount
};

inline const ParameterEnumerationValue kPairMenu[] = {{0, "1/2"}, {1, "3/4"}, {2, "5/6"}, {3, "7/8"}};
inline const ParameterEnumerationValue kTestMenu[] = {{0, "Off"}, {1, "DC"}, {2, "Walk"}, {3, "Ramp"}, {4, "Pair finder"}, {5, "Tone"}};
inline const ParameterEnumerationValue kRoleMenu[] = {{0, "CV pair"}, {1, "ES-5"}};
inline const ParameterEnumerationValue kFinderMenu[] = {{0, "-"}, {1, "1/2"}, {2, "3/4"}, {3, "5/6"}, {4, "7/8"}};
inline const ParameterEnumerationValue kStatusMenu[] = {{0, "OK"}, {1, "Settings errors"}, {2, "No bus"}};

inline ParamDef paramDef(uint32_t index)
{
    switch (index) {
    case kParamPair: return {"ES-3 Pair", "pair", kPkMenu, 0, 3, 3, "", kPairMenu};
    case kParamTest: return {"Test", "test", kPkMenu, 0, kNumTestModes - 1, 0, "", kTestMenu};
    case kParamTestVolts: return {"Test Volts", "test_volts", kPkFloat, -10, 10, 0, "V"};
    case kParamRole: return {"Role", "role", kPkOutInt, 0, 1, 0, "", kRoleMenu};
    case kParamFinderPair: return {"Finder Pair", "finder_pair", kPkOutInt, 0, 4, 0, "", kFinderMenu};
    case kParamWriters: return {"Active Outputs", "active_outputs", kPkOutInt, 0, kNumSockets - 1, 0};
    default: return {"Status", "status", kPkOutInt, 0, 2, 0, "", kStatusMenu};
    }
}

// Port groups: the settings (one CLAP page, tools/pages.py CV_PAGES["es_out"]) and the readouts.
enum GroupId { gOutput, gStatus, kNumGroups };
inline const ParamGroupDef kGroups[kNumGroups] = {{"ES Out", "es_out"}, {"Status", "status"}};

inline uint32_t paramGroup(uint32_t index) { return index <= kParamTestVolts ? gOutput : gStatus; }

END_NAMESPACE_DISTRHO
