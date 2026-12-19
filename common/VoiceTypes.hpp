// VoiceTypes.hpp - parameter description types shared by the generated tables.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include "Parameters.h" // firmware ParamEnums (PAR_*)

namespace maquina {

enum class ParamKind : uint8_t {
    Int,       // firmware value fwMin..fwMax, shown as value + offset
    Enum,      // firmware value = label index
    Toggle,    // 0/1
    Retrigger, // Off/On -> firmware value 0 / own voice number + 1
    ModTarget, // label index -> modTargets[] index (targets[])
    Note,      // 0 = any note, else that note only
};

struct VoiceParam {
    const char* symbol;   // LV2 symbol: API, never rename
    const char* name;
    uint8_t page;         // firmware menu sub-page 0..7
    uint16_t fwPar;       // firmware ParamEnums index
    ParamKind kind;
    int16_t offset;       // display offset for Int (PM63 -> -63, coarse -> -60)
    uint8_t fwMin, fwMax; // range in plugin units before offset
    const char* const* labels;
    uint8_t numLabels;
    const uint8_t* targets; // ModTarget: modTargets[] index per label
    int16_t def;            // default in plugin units (firmware Initkit)
};

// VoiceDef::voice of the non-LXR voices
constexpr uint8_t kDredrumVoice = 16;  // Maquina Dredrum (euro-modules/dredrum/engine/)
constexpr uint8_t kPlethoraVoice = 17; // Maquina Plethora (befaco/plethora/engine/)
constexpr uint8_t kOneiroiVoice = 18;   // Maquina Oneiroi (befaco/oneiroi/engine/)
constexpr uint8_t kOneiroiFxVoice = 19; // Maquina Oneiroi FX (befaco/oneiroi/engine/, no oscillators)
constexpr uint8_t kKlangVoice = 20;     // Maquina Klang (mutable-instruments/klang/engine/, Plaits)
constexpr uint8_t kKlongVoice = 21;     // Maquina Klong (mutable-instruments/klong/engine/, Rings)
constexpr uint8_t kKlongFxVoice = 22;   // Maquina Klong FX (the same, excited by the audio input)
constexpr uint8_t kAcidaVoice = 23;     // Maquina Acida (openrb/acida/engine/, OpenRB-338's 303)
constexpr uint8_t kAcidaFxVoice = 24;   // Maquina Acida FX (OpenRB-338's distortion, PCF, compressor, delay)
constexpr uint8_t kBl101Voice = 25;     // Maquina BL-101 (s1vave/bl101/engine/, S1Vave's synth)
constexpr uint8_t kBl101FxVoice = 26;   // Maquina BL-101 FX (S1Vave's chorus, delay, reverb, lo-fi)
constexpr uint8_t kLa50Voice = 27;      // Maquina LA-50 (lasynth/la50/engine/, LA synthesis playing D-50 patches)
constexpr uint8_t kStringsVoice = 28;   // Maquina Strings (stringmachine/strings/engine/, string machine + wavetables)
constexpr uint8_t kAetherVoice = 29;    // Maquina Aether (soundscape/aether/engine/, stereo texture synth + shimmer)
constexpr uint8_t kAetherFxVoice = 30;  // Maquina Aether FX (soundscape/aether/engine/, spatial + freq-shift + shimmer FX)
constexpr uint8_t kSpiceVoice = 31;     // Maquina Spice (open303/spice/engine/, Open303 diode-ladder 303 synth)
constexpr uint8_t kArrayVoice = 32;     // Maquina Array (array/array/engine/, Beads-inspired granular/delay/reverb)
constexpr uint8_t kNebelVoice = 33;     // Maquina Nebel (mutable-instruments/nebel/engine/, Clouds Superparasites)
constexpr uint8_t kDrumTrxVoice = 34;   // Maquina Drum TRX (elektron/, MD OS 1.63 TRX family)
constexpr uint8_t kDrumEfmVoice = 35;   // Maquina Drum EFM (elektron/, MD OS 1.63 EFM family)
constexpr uint8_t kDrumE12Voice = 36;   // Maquina Drum E12 (elektron/, MD OS 1.63 E12 family)
constexpr uint8_t kDrumPiVoice = 37;    // Maquina Drum PI (elektron/, MD OS 1.63 P-I family)
constexpr uint8_t kDrumFxVoice = 38;    // Maquina Drum FX (elektron/, MD OS 1.63 INP + Track/Master FX)
constexpr uint8_t kMonoSwVoice = 39;    // Maquina Mono SW (elektron/, MM OS 1.32b SuperWave)
constexpr uint8_t kMonoSidVoice = 40;   // Maquina Mono SID (elektron/, MM OS 1.32b SID 6581)
constexpr uint8_t kMonoFmVoice = 41;    // Maquina Mono FM+ (elektron/, MM OS 1.32b FM+)
constexpr uint8_t kMonoVoVoice = 42;    // Maquina Mono VO (elektron/, MM OS 1.32b VO-6)
constexpr uint8_t kMonoDigiVoice = 43;  // Maquina Mono Digi (elektron/, MM OS 1.32b DigiPro)
constexpr uint8_t kMonoFxVoice = 44;    // Maquina Mono FX (elektron/, MM OS 1.32b FX machines)
constexpr uint8_t kDrumAllVoice = 45;   // Maquina Drum (elektron/, All-in-One 16-track MD OS 1.63 + Master FX)
constexpr uint8_t kMonoAllVoice = 46;   // Maquina Mono (elektron/, All-in-One 6-track MM OS 1.32b Multi / Poly-6)
// the LXR-02 voices (EngineHost); everything else is a Maquina port of another device
inline bool isLxrVoice(uint8_t voice) { return voice < kDredrumVoice; }
inline bool isOneiroi(uint8_t voice) { return voice == kOneiroiVoice || voice == kOneiroiFxVoice; }
inline bool isKlong(uint8_t voice) { return voice == kKlongVoice || voice == kKlongFxVoice; }
// the Mutable Instruments ports (Maquina Klang, Klong, Klong FX)
inline bool isMutable(uint8_t voice) { return voice == kKlangVoice || isKlong(voice); }
inline bool isAcida(uint8_t voice) { return voice == kAcidaVoice || voice == kAcidaFxVoice; }
inline bool isBl101(uint8_t voice) { return voice == kBl101Voice || voice == kBl101FxVoice; }
inline bool isLa50(uint8_t voice) { return voice == kLa50Voice; }
inline bool isStrings(uint8_t voice) { return voice == kStringsVoice; }
inline bool isAether(uint8_t voice) { return voice == kAetherVoice || voice == kAetherFxVoice; }
inline bool isSpice(uint8_t voice) { return voice == kSpiceVoice; }
inline bool isArray(uint8_t voice) { return voice == kArrayVoice; }
inline bool isNebel(uint8_t voice) { return voice == kNebelVoice; }
inline bool isElektronDrum(uint8_t voice) { return (voice >= kDrumTrxVoice && voice <= kDrumFxVoice) || voice == kDrumAllVoice; }
inline bool isElektronMono(uint8_t voice) { return (voice >= kMonoSwVoice && voice <= kMonoFxVoice) || voice == kMonoAllVoice; }
inline bool isElektron(uint8_t voice) { return voice >= kDrumTrxVoice && voice <= kMonoAllVoice; }
inline bool isElektronFx(uint8_t voice) { return voice == kDrumFxVoice || voice == kMonoFxVoice; }
inline bool isElektronMulti(uint8_t voice) { return voice == kDrumAllVoice || voice == kMonoAllVoice; }
// voices built from 3 channels/oscillators with their own random ROLL/RND
// switches; no extra (LXR) parameters
inline bool hasChannels(uint8_t voice) { return voice == kDredrumVoice || voice == kPlethoraVoice; }

struct VoiceDef {
    const char* id;
    const char* name;
    uint8_t voice;        // engine voice slot (LxrVoice), or kDredrumVoice ... kStringsVoice
    const VoiceParam* params;
    uint32_t numParams;
};

} // namespace maquina
