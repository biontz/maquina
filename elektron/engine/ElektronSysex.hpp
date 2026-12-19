// ElektronSysex.hpp - Official MD OS 1.63 (product 0x02) & MM OS 1.32b (product 0x03)
// real-time SysEx builders verified against Appendix C and Phase 1 firmware tests.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace maquina {
namespace elektron {

// Machinedrum (0x02): Set MIDI note map (0x5A) — bind note (0..127) to track (0..15)
inline std::vector<uint8_t> mdSetNoteMap(uint8_t note, uint8_t track)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5A, uint8_t(note & 0x7F), uint8_t(track & 0x0F), 0xF7 };
}

// Machinedrum (0x02): Assign Machine (0x5B) — init: 0=synth, 1=synth+fx, 2=synth+fx+routing
inline std::vector<uint8_t> mdAssignMachine(uint8_t track, uint8_t machineId, uint8_t init = 2)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5B, uint8_t(track & 0x0F),
             uint8_t(machineId & 0x7F), 0x00, uint8_t(init & 0x03), 0xF7 };
}

// Machinedrum (0x02): Assign Track Output Routing (0x5C) — out: 6 = Main stereo A/B
inline std::vector<uint8_t> mdSetRouting(uint8_t track, uint8_t out = 6)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x5C, uint8_t(track & 0x0F), uint8_t(out & 0x07), 0xF7 };
}

// Machinedrum (0x02): Master FX parameter (0x5D=Delay, 0x5E=Reverb, 0x5F=EQ, 0x60=Dynamix)
inline std::vector<uint8_t> mdSetMasterFx(uint8_t cmd, uint8_t param, uint8_t val)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, cmd, uint8_t(param & 0x07), uint8_t(val & 0x7F), 0xF7 };
}

// Machinedrum (0x02): Track LFO parameter (0x62) — param 0..7
inline std::vector<uint8_t> mdSetLfo(uint8_t track, uint8_t param, uint8_t val)
{
    const uint8_t tp = uint8_t(((track & 0x0F) << 3) | (param & 0x07));
    return { 0xF0, 0x00, 0x20, 0x3C, 0x02, 0x00, 0x62, tp, uint8_t(val & 0x7F), 0xF7 };
}

// Machinedrum (0x02) / Monomachine (0x03): Set Tempo (0x61), BPM 30..300
inline std::vector<uint8_t> setTempoSysex(bool isMono, double bpm)
{
    const double clamped = std::clamp(bpm, 30.0, 300.0);
    const uint32_t v = uint32_t(std::lround(clamped * 24.0));
    const uint8_t hi = uint8_t((v >> 7) & 0x7F);
    const uint8_t lo = uint8_t(v & 0x7F);
    return { 0xF0, 0x00, 0x20, 0x3C, uint8_t(isMono ? 0x03 : 0x02), 0x00, 0x61, hi, lo, 0xF7 };
}

// Monomachine (0x03): Assign Machine (0x5B) — init: 0=none, 1=all pages, 2=synth page
inline std::vector<uint8_t> mmAssignMachine(uint8_t track, uint8_t machineId, uint8_t init = 1)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5B, uint8_t(track & 0x07),
             uint8_t(machineId & 0x7F), uint8_t(init & 0x03), 0xF7 };
}

// Monomachine (0x03): Assign Track Routing (0x5C) — outMask: 1=Bus AB, inMask: 3=In A+B
inline std::vector<uint8_t> mmSetRouting(uint8_t track, uint8_t outMask, uint8_t inMask)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x5C, uint8_t(track & 0x07),
             uint8_t(outMask & 0x07), uint8_t(inMask & 0x07), 0xF7 };
}

// Monomachine (0x03): Set Audio Mode (0x71 0x20) — 0=Mono, 1=Poly-6
inline std::vector<uint8_t> mmSetPolyMode(bool poly)
{
    return { 0xF0, 0x00, 0x20, 0x3C, 0x03, 0x00, 0x71, 0x20, uint8_t(poly ? 1 : 0), 0xF7 };
}

// Machinedrum multi-track MIDI CC addressing (Base Channel 1..4 -> Tracks 0..15)
inline uint8_t mdTrackCh(uint8_t track) { return uint8_t((track >> 2) & 0x03); }
inline uint8_t mdTrackLevelCc(uint8_t track) { return uint8_t(8 + (track & 0x03)); }
inline uint8_t mdTrackMuteCc(uint8_t track) { return uint8_t(12 + (track & 0x03)); }
inline uint8_t mdTrackBaseCc(uint8_t track)
{
    static constexpr uint8_t kBase[4] = { 16, 40, 72, 96 };
    return kBase[track & 0x03];
}

// Map plugin OutBus enum (0=Main AB, 1=Out A, 2=Out B, 3=Out C, 4=Out D, 5=Out E, 6=Out F) -> MD 0x5C value
inline uint8_t mdOutBusToHw(uint8_t bus)
{
    static constexpr uint8_t kMap[7] = { 6, 0, 1, 2, 3, 4, 5 };
    return kMap[bus < 7 ? bus : 0];
}

// Map plugin OutBus enum (0=AB, 1=CD, 2=EF) -> MM 0x5C outMask
inline uint8_t mmOutBusToMask(uint8_t bus)
{
    static constexpr uint8_t kMap[3] = { 1, 2, 4 };
    return kMap[bus < 3 ? bus : 0];
}

// Map plugin InBus enum (0=None, 1=Bus AB, 2=Bus CD, 3=Bus EF) -> MM 0x5C inMask
inline uint8_t mmInBusToMask(uint8_t bus)
{
    static constexpr uint8_t kMap[4] = { 0, 1, 2, 4 };
    return kMap[bus < 4 ? bus : 0];
}

} // namespace elektron
} // namespace maquina
