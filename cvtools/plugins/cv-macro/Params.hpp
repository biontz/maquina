// Params.hpp - CV Macro parameters, shared by the plugin and its editor.
// Order (banks of 8): Value 1-8, Output 1-8, Range 1-8, Slew 1-8, CC 1-8, Conflicts.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../PluginParams.hpp"
#include "CvMacroEngine.hpp"

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Group { kValue, kOutput, kRange, kSlew, kCc, kNumGroups };
constexpr uint32_t kParamConflicts = kNumGroups * kMacroChannels;
constexpr uint32_t kParamCount = kParamConflicts + 1;

inline ParamDef paramDef(uint32_t index)
{
    static const char *const valueN[] = {"Value 1", "Value 2", "Value 3", "Value 4", "Value 5", "Value 6", "Value 7", "Value 8"};
    static const char *const valueS[] = {"value_1", "value_2", "value_3", "value_4", "value_5", "value_6", "value_7", "value_8"};
    static const char *const outN[] = {"Output 1", "Output 2", "Output 3", "Output 4", "Output 5", "Output 6", "Output 7", "Output 8"};
    static const char *const outS[] = {"output_1", "output_2", "output_3", "output_4", "output_5", "output_6", "output_7", "output_8"};
    static const char *const rangeN[] = {"Range 1", "Range 2", "Range 3", "Range 4", "Range 5", "Range 6", "Range 7", "Range 8"};
    static const char *const rangeS[] = {"range_1", "range_2", "range_3", "range_4", "range_5", "range_6", "range_7", "range_8"};
    static const char *const slewN[] = {"Slew 1", "Slew 2", "Slew 3", "Slew 4", "Slew 5", "Slew 6", "Slew 7", "Slew 8"};
    static const char *const slewS[] = {"slew_1", "slew_2", "slew_3", "slew_4", "slew_5", "slew_6", "slew_7", "slew_8"};
    static const char *const ccN[] = {"CC 1", "CC 2", "CC 3", "CC 4", "CC 5", "CC 6", "CC 7", "CC 8"};
    static const char *const ccS[] = {"cc_1", "cc_2", "cc_3", "cc_4", "cc_5", "cc_6", "cc_7", "cc_8"};
    if (index >= kParamConflicts) return {"Conflicts", "conflicts", kPkOutInt, 0, 1000000, 0};
    const int i = int(index) % kMacroChannels;
    switch (int(index) / kMacroChannels) {
    case kValue: return {valueN[i], valueS[i], kPkFloat, 0, 1, 0};
    case kOutput: return {outN[i], outS[i], kPkSocket, 0, kNumSockets - 1, 0};
    case kRange: return {rangeN[i], rangeS[i], kPkRange, 0, kNumMacroRanges - 1, 0};
    case kSlew: return {slewN[i], slewS[i], kPkFloat, 0, 5000, 0, "ms"};
    default: return {ccN[i], ccS[i], kPkInt, 0, 119, 0};
    }
}

// Port groups = the banks of 8 above = the pages of tools/pages.py
// CV_PAGES["cv_macro"]; Conflicts (a readout) in Status.
inline const ParamGroupDef kGroups[kNumGroups + 1] = {
    {"Values", "values"}, {"Outputs", "outputs"}, {"Ranges", "ranges"}, {"Slew", "slew"}, {"CC", "cc"}, {"Status", "status"}};
constexpr uint32_t kNumPortGroups = kNumGroups + 1;

inline uint32_t paramGroup(uint32_t index) { return index >= kParamConflicts ? uint32_t(kNumGroups) : index / kMacroChannels; }

END_NAMESPACE_DISTRHO
