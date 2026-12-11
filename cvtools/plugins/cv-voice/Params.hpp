// Params.hpp - CV Voice parameters, shared by the plugin and its editor.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../PluginParams.hpp"
#include "CvVoiceEngine.hpp"
#include "CvVcoProfiles.hpp"
#include "CvCalibration.hpp"

START_NAMESPACE_DISTRHO

using namespace maquina::cv;

enum Param {
    pPitchOut, pGateOut, pTrigOut, pVelOut, pModAOut, pModBOut, pChannel, pPriority,
    pGlideMode, pGlideShape, pGlideTime, pRetrigger, pRootNote, pTranspose, pSemitone, pFine,
    pModASource, pModACc, pModARange, pModASlew, pModBSource, pModBCc, pModBRange, pModBSlew,
    pBendRange, pVelRange, pTrigLength, pPitchVolts, pGate, pConflicts,
    // Appended 2026-12 (indices above stay stable for saved projects).
    pEnv1Out, pEnv1Attack, pEnv1Decay, pEnv1Sustain, pEnv1Release, pEnv1Range, pEnv1Vel,
    pEnv2Out, pEnv2Attack, pEnv2Decay, pEnv2Sustain, pEnv2Release, pEnv2Range, pEnv2Vel,
    pEnv1Volts, pEnv2Volts,
    // Appended 2026-12: tuning (docs/calibration.md).
    pTuning, pScaleTrim, pTuneOffset, pProfile, pProfileTune, pProfileState, pNoteNow,
    // Appended 2026-12: auto-calibration (docs/calibration.md, phase 2).
    pCalibrate, pCalState, pCalStep, pCalHz,
    pCount
};

inline const ParameterEnumerationValue kChannelMenu[] = {
    {0, "Omni"}, {1, "1"}, {2, "2"}, {3, "3"}, {4, "4"}, {5, "5"}, {6, "6"}, {7, "7"}, {8, "8"},
    {9, "9"}, {10, "10"}, {11, "11"}, {12, "12"}, {13, "13"}, {14, "14"}, {15, "15"}, {16, "16"}};
inline const ParameterEnumerationValue kPriorityMenu[] = {{0, "Last"}, {1, "Low"}, {2, "High"}};
inline const ParameterEnumerationValue kGlideModeMenu[] = {{0, "Off"}, {1, "Always"}, {2, "Legato"}};
inline const ParameterEnumerationValue kGlideShapeMenu[] = {{0, "Linear"}, {1, "Exponential"}};
inline const ParameterEnumerationValue kTuningMenu[] = {{0, "Default"}, {1, "Manual"}, {2, "VCO"}};
static_assert(sizeof kTuningMenu / sizeof kTuningMenu[0] == int(TuningMode::Count), "tuning menu");
// Profile State: what VCO mode is using right now.
enum ProfileState { kProfileOff = 0, kProfileOk, kProfileEmpty, kProfileOtherSocket };
inline const ParameterEnumerationValue kProfileStateMenu[] = {{0, "Off"}, {1, "OK"}, {2, "Empty slot"}, {3, "Other socket"}};
inline const ParameterEnumerationValue kCalStateMenu[] = {
    {0, "Idle"}, {1, "Calibrating"}, {2, "Done"}, {3, "No signal"}, {4, "Unstable"}, {5, "Out of range"}};
static_assert(sizeof kCalStateMenu / sizeof kCalStateMenu[0] == int(CalState::Count), "calibration state menu");
inline const ParameterEnumerationValue kModSourceMenu[] = {{0, "Mod Wheel"}, {1, "Aftertouch"}, {2, "Pitch Bend"}, {3, "Velocity"}, {4, "CC"}};

inline const ParamDef kDefs[pCount] = {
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
    {"Env 1 Out", "env1_out", kPkSocket, 0, kNumSockets - 1, 0},
    {"Env 1 Attack", "env1_attack", kPkFloat, kEnvMinMs, kEnvMaxMs, 5, "ms", nullptr, true},
    {"Env 1 Decay", "env1_decay", kPkFloat, kEnvMinMs, kEnvMaxMs, 200, "ms", nullptr, true},
    {"Env 1 Sustain", "env1_sustain", kPkFloat, 0, 100, 70, "%"},
    {"Env 1 Release", "env1_release", kPkFloat, kEnvMinMs, kEnvMaxMs, 300, "ms", nullptr, true},
    {"Env 1 Range", "env1_range", kPkRange, 0, kNumMacroRanges - 1, 0},
    {"Env 1 Velocity", "env1_vel", kPkFloat, 0, 100, 0, "%"},
    {"Env 2 Out", "env2_out", kPkSocket, 0, kNumSockets - 1, 0},
    {"Env 2 Attack", "env2_attack", kPkFloat, kEnvMinMs, kEnvMaxMs, 5, "ms", nullptr, true},
    {"Env 2 Decay", "env2_decay", kPkFloat, kEnvMinMs, kEnvMaxMs, 200, "ms", nullptr, true},
    {"Env 2 Sustain", "env2_sustain", kPkFloat, 0, 100, 70, "%"},
    {"Env 2 Release", "env2_release", kPkFloat, kEnvMinMs, kEnvMaxMs, 300, "ms", nullptr, true},
    {"Env 2 Range", "env2_range", kPkRange, 0, kNumMacroRanges - 1, 0},
    {"Env 2 Velocity", "env2_vel", kPkFloat, 0, 100, 0, "%"},
    {"Env 1", "env1_volts", kPkOutFloat, -10, 10, 0, "V"},
    {"Env 2", "env2_volts", kPkOutFloat, -10, 10, 0, "V"},
    {"Tuning", "tuning", kPkMenu, 0, 2, 0, "", kTuningMenu},
    {"Scale Trim", "scale_trim", kPkFloat, -100, 100, 0, "ct"},
    {"Offset", "tune_offset", kPkFloat, -1200, 1200, 0, "ct"},
    {"Profile", "profile", kPkInt, 1, kVcoProfiles, 1},
    {"Profile Tune", "profile_tune", kPkBool, 0, 1, 1},
    {"Profile State", "profile_state", kPkOutInt, 0, 3, 0, "", kProfileStateMenu},
    {"Note", "note_now", kPkOutFloat, -24, 151, 48},
    {"Calibrate", "calibrate", kPkBool, 0, 1, 0},
    {"Calibration", "cal_state", kPkOutInt, 0, int(CalState::Count) - 1, 0, "", kCalStateMenu},
    {"Calibration Step", "cal_step", kPkOutInt, 0, kCalSteps, 0},
    {"Calibration Hz", "cal_hz", kPkOutFloat, 0, 20000, 0, "Hz"},
};

// Port groups = the pages of tools/pages.py CV_PAGES["cv_voice"] (each control
// in the group of one page it is on).
enum GroupId { gPitch, gEnv1, gEnv2, gMod, gMidi, gOutputs, gStatus, gTune, kNumGroups };
inline const ParamGroupDef kGroups[kNumGroups] = {
    {"Pitch", "pitch"}, {"Env 1", "env_1"}, {"Env 2", "env_2"}, {"Mod", "mod"},
    {"MIDI / Gate", "midi_gate"}, {"Outputs", "outputs"}, {"Status", "status"}, {"Tune", "tune"}};

inline uint32_t paramGroup(uint32_t index)
{
    switch (index) {
    case pGlideTime: case pGlideMode: case pGlideShape: case pBendRange:
    case pTranspose: case pSemitone: case pFine: case pRootNote: return gPitch;
    case pEnv1Attack: case pEnv1Decay: case pEnv1Sustain: case pEnv1Release: case pEnv1Range: case pEnv1Vel: return gEnv1;
    case pEnv2Attack: case pEnv2Decay: case pEnv2Sustain: case pEnv2Release: case pEnv2Range: case pEnv2Vel: return gEnv2;
    case pModASource: case pModACc: case pModARange: case pModASlew:
    case pModBSource: case pModBCc: case pModBRange: case pModBSlew: return gMod;
    case pChannel: case pPriority: case pRetrigger: case pTrigLength: case pVelRange: return gMidi;
    case pPitchOut: case pGateOut: case pTrigOut: case pVelOut:
    case pModAOut: case pModBOut: case pEnv1Out: case pEnv2Out: return gOutputs;
    case pTuning: case pScaleTrim: case pTuneOffset: case pProfile: case pProfileTune: case pCalibrate: return gTune;
    default: return gStatus; // readouts
    }
}

END_NAMESPACE_DISTRHO
