// CvSockets.hpp - the hardware sockets a Maquina CV Tools output can be sent to
// (the "Output" menu of every plugin), the user's ES-3 / ES-5 / ESX setup, and the
// voltage <-> sample/code conversion with per-socket calibration.
//
// Socket indices are stable: they are stored in presets and host projects. Only
// append new sockets at the end.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "EsEncoders.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace maquina::cv {

enum class SocketKind : uint8_t { None, Cv, Gate };
enum class SocketGroup : uint8_t { Off, Es3, Es5Gate, Esx8Cv, Esx8Gt };

constexpr int kSocketOff = 0;
constexpr int kEs3First = 1;      // ES-3 1..8
constexpr int kEs5GateFirst = 9;  // ES-5 Gate 1..8 (ES-5 header 1)
constexpr int kEsx8CvFirst = 17;  // ESX-8CV 1..8
constexpr int kEsx8GtFirst = 25;  // ESX-8GT 1..8
constexpr int kNumSockets = 33;

struct SocketInfo {
    SocketGroup group = SocketGroup::Off;
    SocketKind kind = SocketKind::None;
    int channel = 0; // 0-based within the group
};

inline SocketInfo socketInfo(int s)
{
    if (s >= kEs3First && s < kEs3First + 8) return {SocketGroup::Es3, SocketKind::Cv, s - kEs3First};
    if (s >= kEs5GateFirst && s < kEs5GateFirst + 8) return {SocketGroup::Es5Gate, SocketKind::Gate, s - kEs5GateFirst};
    if (s >= kEsx8CvFirst && s < kEsx8CvFirst + 8) return {SocketGroup::Esx8Cv, SocketKind::Cv, s - kEsx8CvFirst};
    if (s >= kEsx8GtFirst && s < kEsx8GtFirst + 8) return {SocketGroup::Esx8Gt, SocketKind::Gate, s - kEsx8GtFirst};
    return {};
}

inline std::string socketName(int s)
{
    const SocketInfo i = socketInfo(s);
    char buf[24];
    switch (i.group) {
    case SocketGroup::Es3: std::snprintf(buf, sizeof buf, "ES-3 %d", i.channel + 1); break;
    case SocketGroup::Es5Gate: std::snprintf(buf, sizeof buf, "ES-5 Gate %d", i.channel + 1); break;
    case SocketGroup::Esx8Cv: std::snprintf(buf, sizeof buf, "ESX-8CV %d", i.channel + 1); break;
    case SocketGroup::Esx8Gt: std::snprintf(buf, sizeof buf, "ESX-8GT %d", i.channel + 1); break;
    default: return "Off";
    }
    return buf;
}

// Calibration of one CV socket: volts = voltsPerUnit * x + offsetVolts, where x is
// the ES-3 sample value (-1..1) or the ESX-8CV DAC code (-2048..2047).
struct SocketCal {
    float voltsPerUnit = 0.f; // 0 = use the default for the group
    float offsetVolts = 0.f;
};

// ES-3 full scale (volts at sample 1.0). Not stated in the ES-3 manual: 10 V is the
// starting assumption, corrected per socket by the multimeter wizard.
constexpr float kEs3DefaultVoltsPerUnit = 10.f;
// ESX-8CV: factory calibrated for +-5.33 V over the 12-bit range (jumper off).
constexpr float kEsx8CvDefaultVoltsPerCode = 5.33f / 2048.f;
// With the range jumper fitted: about +-9.1..9.5 V, uncalibrated.
constexpr float kEsx8CvWideVoltsPerCode = 9.3f / 2048.f;

// The user's hardware setup (settings file maquina-cv.json).
struct HardwareSetup {
    int es5Pair = 3;          // ES-3 pair feeding the ES-5: 0 = 1/2 .. 3 = 7/8 (factory), -1 = no ES-5
    int esx8CvHeader = 0;     // ES-5 header 2..6 of the ESX-8CV, 0 = not connected
    int esx8GtHeader = 0;     // ES-5 header 1..6 of the ESX-8GT (1 = mirrors the ES-5 gates), 0 = not connected
    bool es5SafeMode = true;  // headers 3 and 6 unused (see EsEncoders.hpp)
    bool gateMsbFirst = false; // bit order of gates within a header byte
    bool esx8CvWideRange = false;
    float cvGateVolts = 5.f;  // level when a CV socket is used as a gate
    std::array<SocketCal, kNumSockets> cal{};
};

// Is a socket usable with this setup (shown in the Output menu)?
inline bool socketAvailable(int s, const HardwareSetup &hw)
{
    const SocketInfo i = socketInfo(s);
    // An expander needs an ES-5, a header 1..6, not the other expander's header,
    // and in safe mode not header 3 or 6. Header 1 carries the same signals as the
    // ES-5's own gate jacks: an ESX-8GT there mirrors them (the menu then lists
    // those 8 gates once, as ESX-8GT), an ESX-8CV there cannot work.
    const auto headerOk = [&](int header, int otherHeader) {
        return hw.es5Pair >= 0 && header >= 1 && header <= 6 && header != otherHeader
            && (!hw.es5SafeMode || es5HeaderUsableInSafeMode(header));
    };
    switch (i.group) {
    case SocketGroup::Off: return true;
    case SocketGroup::Es3: return hw.es5Pair < 0 || i.channel / 2 != hw.es5Pair;
    case SocketGroup::Es5Gate: return hw.es5Pair >= 0 && hw.esx8GtHeader != 1;
    case SocketGroup::Esx8Cv: return hw.esx8CvHeader != 1 && headerOk(hw.esx8CvHeader, hw.esx8GtHeader);
    case SocketGroup::Esx8Gt: return headerOk(hw.esx8GtHeader, hw.esx8CvHeader);
    }
    return false;
}

inline float defaultVoltsPerUnit(SocketGroup g, const HardwareSetup &hw)
{
    if (g == SocketGroup::Es3) return kEs3DefaultVoltsPerUnit;
    if (g == SocketGroup::Esx8Cv) return hw.esx8CvWideRange ? kEsx8CvWideVoltsPerCode : kEsx8CvDefaultVoltsPerCode;
    return 0.f;
}

// Volts -> ES-3 sample (-1..1) or ESX-8CV code (-2048..2047), calibrated, clamped.
inline float voltsToUnits(int s, float volts, const HardwareSetup &hw)
{
    const SocketInfo i = socketInfo(s);
    if (i.kind != SocketKind::Cv) return 0.f;
    const SocketCal &c = hw.cal[size_t(s)];
    const float vpu = c.voltsPerUnit > 0.f ? c.voltsPerUnit : defaultVoltsPerUnit(i.group, hw);
    const float x = (volts - c.offsetVolts) / vpu;
    if (i.group == SocketGroup::Es3) return std::fmax(-1.f, std::fmin(x, 1.f));
    return std::fmax(-2048.f, std::fmin(std::nearbyint(x), 2047.f));
}

// Finite check that survives -ffast-math (DPF builds with it; std::isfinite
// may then be folded to true): exponent bits all ones = inf or NaN.
inline bool isFiniteFloat(float f)
{
    uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

// Output voltage ranges offered by the plugins (CV Macro knobs, CV Voice
// velocity and mod CVs). Stored in presets: append only.
enum class MacroRange : int { Uni5 = 0, Uni10, Bi5, Bi10, Bi2_5, Uni8, Count };
constexpr int kNumMacroRanges = int(MacroRange::Count);

inline void macroRangeVolts(MacroRange r, float &lo, float &hi)
{
    switch (r) {
    case MacroRange::Uni5: lo = 0.f; hi = 5.f; break;
    case MacroRange::Uni10: lo = 0.f; hi = 10.f; break;
    case MacroRange::Bi5: lo = -5.f; hi = 5.f; break;
    case MacroRange::Bi10: lo = -10.f; hi = 10.f; break;
    case MacroRange::Bi2_5: lo = -2.5f; hi = 2.5f; break;
    case MacroRange::Uni8: lo = 0.f; hi = 8.f; break; // 8 octaves at 1 V/oct
    default: lo = 0.f; hi = 5.f; break;
    }
}

// Multimeter wizard: two measured points (requested units -> measured volts).
inline bool calibrateFromTwoPoints(SocketCal &c, float units0, float volts0, float units1, float volts1)
{
    if (std::fabs(units1 - units0) < 1e-9f) return false;
    const float vpu = (volts1 - volts0) / (units1 - units0);
    if (!isFiniteFloat(vpu) || !isFiniteFloat(volts0) || !(vpu > 0.f)) return false;
    c.voltsPerUnit = vpu;
    c.offsetVolts = volts0 - vpu * units0;
    return true;
}

} // namespace maquina::cv
