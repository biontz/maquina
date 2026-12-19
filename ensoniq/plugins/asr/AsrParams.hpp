// AsrParams.hpp - Shared parameter indices and direct-access interface for Maquina ASR.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>

namespace maquina {
namespace ensoniq {

class EnsoniqHost;

enum AsrParam : uint32_t {
    // Page 1: Main / Mix
    kParamVolume = 0,
    kParamInputLevel,
    kParamPatchSelect,
    kParamTrack,
    kParamDataEntry,
    kParamFxBypass,
    kParamAuxSplit,
    kParamFastDisk,

    // Page 2: Panel Mode / Navigation
    kParamBtnLoad,
    kParamBtnEdit,
    kParamBtnCommand,
    kParamBtnEffects,
    kParamBtnLeft,
    kParamBtnRight,
    kParamBtnUp,
    kParamBtnDown,

    // Page 3: Actions / Transport / System
    kParamBtnYes,
    kParamBtnNo,
    kParamBtnPlay,
    kParamBtnStop,
    kParamBtnRec,
    kParamBtnSample,
    kParamAutoSleep,
    kParamBtnReset,

    kParamCount
};

enum AsrState : uint32_t {
    kStateDisk = 0,
    kStateMachine,
    kStateCount
};

// Resolved in Plugin.cpp so UI accesses EnsoniqHost from DPF's Plugin* safely
// without multiple-inheritance void* pointer adjustment bugs.
EnsoniqHost* getAsrHostFromPluginPtr(void* pluginInstancePtr) noexcept;

} // namespace ensoniq
} // namespace maquina
