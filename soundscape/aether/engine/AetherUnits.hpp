// AetherUnits.hpp - parameter conversions, curves, tempo divisions, and algorithm
// metadata shared by AetherEngine, AetherHost, and DrumUI.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace maquina::aether {

constexpr double kRate = 48000.0;
constexpr float kRateF = 48000.0f;
constexpr int kMaxBlock = 32;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

// ---------------------------------------------------------------------------
// Algorithm and bank metadata (read dynamically by engine & UI; §3.6a)

enum class ProcMode : uint8_t { Chamber = 0, Diffuse = 1, BbdTaps = 2 };

struct AlgoInfo {
    uint8_t bank;        // 1-based bank number (1..4)
    uint8_t slot;        // 1-based slot inside bank (1..9)
    const char* bankName;
    const char* name;    // full popup/param name
    const char* genTag;  // read-only GENERATOR OLED badge
    const char* procTag; // read-only PROCESSOR OLED badge
    ProcMode proc;
};

constexpr int kNumAlgos = 24;

static const AlgoInfo kAetherAlgos[kNumAlgos] = {
    // Bank 1: ORIGIN
    { 1, 1, "ORIGIN", "Dual Analog",      "DUAL ANALOG", "CHAMBER",  ProcMode::Chamber },
    { 1, 2, "ORIGIN", "Wavefold Pair",    "WAVEFOLD",    "DIFFUSE",  ProcMode::Diffuse },
    { 1, 3, "ORIGIN", "WT Phase Mod",     "WT PHASE",    "CHAMBER",  ProcMode::Chamber },
    { 1, 4, "ORIGIN", "Diatonic Cluster", "CLUSTER Q",   "DIFFUSE",  ProcMode::Diffuse },
    { 1, 5, "ORIGIN", "Free Cluster",     "CLUSTER F",   "CHAMBER",  ProcMode::Chamber },
    { 1, 6, "ORIGIN", "VOSIM Formant",    "VOSIM",       "DIFFUSE",  ProcMode::Diffuse },
    { 1, 7, "ORIGIN", "Vector Pad",       "VECTOR",      "DIFFUSE",  ProcMode::Diffuse },
    { 1, 8, "ORIGIN", "Additive",         "ADDITIVE",    "CHAMBER",  ProcMode::Chamber },
    // Bank 2: ABYSS
    { 2, 1, "ABYSS",  "Supersaw Swarm",   "SUPERSAW",    "DIFFUSE",  ProcMode::Diffuse },
    { 2, 2, "ABYSS",  "Bowed String",     "BOWED STR",   "DIFFUSE",  ProcMode::Diffuse },
    { 2, 3, "ABYSS",  "Modal Resonator",  "MODAL",       "CHAMBER",  ProcMode::Chamber },
    { 2, 4, "ABYSS",  "Through-Zero FM",  "TZFM",        "CHAMBER",  ProcMode::Chamber },
    { 2, 5, "ABYSS",  "Phase Distortion", "PHASE DIST",  "DIFFUSE",  ProcMode::Diffuse },
    { 2, 6, "ABYSS",  "Pulsar Cloud",     "PULSAR",      "DIFFUSE",  ProcMode::Diffuse },
    { 2, 7, "ABYSS",  "Chaos Attractor",  "CHAOS",       "CHAMBER",  ProcMode::Chamber },
    { 2, 8, "ABYSS",  "Aero Noise",       "AERO NOISE",  "DIFFUSE",  ProcMode::Diffuse },
    // Bank 3: XENOS
    { 3, 1, "XENOS",  "Scanned Synth",    "SCANNED",     "DIFFUSE",  ProcMode::Diffuse },
    { 3, 2, "XENOS",  "Stochastic Walk",  "STOCHASTIC",  "CHAMBER",  ProcMode::Chamber },
    { 3, 3, "XENOS",  "Wave Terrain",     "TERRAIN",     "DIFFUSE",  ProcMode::Diffuse },
    { 3, 4, "XENOS",  "Feedback Loop",    "FB LOOP",     "CHAMBER",  ProcMode::Chamber },
    { 3, 5, "XENOS",  "Shift-Reg Chaos",  "SHIFT REG",   "CHAMBER",  ProcMode::Chamber },
    { 3, 6, "XENOS",  "Dual Drone",       "DUAL DRONE",  "CHAMBER",  ProcMode::Chamber },
    { 3, 7, "XENOS",  "Organismic",       "ORGANISM",    "DIFFUSE",  ProcMode::Diffuse },
    { 3, 8, "XENOS",  "Bytebeat CMOS",    "BYTEBEAT",    "CHAMBER",  ProcMode::Chamber },
};

inline const AlgoInfo& algoInfo(int idx)
{
    return kAetherAlgos[std::clamp(idx, 0, kNumAlgos - 1)];
}

static const char* const kFxProcTags[3] = { "CHAMBER", "DIFFUSE", "BBD TAPS" };

// ---------------------------------------------------------------------------
// Log-knee curves (same formula as StringsUnits.hpp / tools/gen_params.py)

struct LogCurve {
    float lo, def, hi;
};

// Keep in sync with tools/gen_params.py AETHER_LOG
constexpr LogCurve kAttackCurve  { 0.001f, 0.18f, 15.0f };
constexpr LogCurve kReleaseCurve { 0.005f, 0.85f, 25.0f };
constexpr LogCurve kGlideCurve   { 0.001f, 0.04f,  2.0f };
constexpr LogCurve kLfoRateCurve { 0.02f,  0.35f, 20.0f };
constexpr LogCurve kTimeCurve    { 0.002f, 0.085f, 0.600f }; // 2 ms .. 600 ms
constexpr LogCurve kRngRateCurve { 0.05f,  2.0f,  40.0f };   // Shift register free rate (Hz)
constexpr LogCurve kWogRateCurve { 0.08f,  1.5f,  25.0f };   // Wander free rate (Hz)

inline float logValue(const LogCurve& c, int step)
{
    const float t = std::clamp(float(step), 0.f, 127.f) / 127.f;
    return c.lo * std::pow(c.hi / c.lo, t);
}

inline int logKnee(const LogCurve& c)
{
    return int(std::floor(127.0 * std::log(double(c.def) / c.lo) / std::log(double(c.hi) / c.lo) + 0.5));
}

inline float glideSeconds(int step)
{
    if (step <= 0) return 0.f;
    return logValue(kGlideCurve, step);
}

// ---------------------------------------------------------------------------
// Tempo-sync divisions for TIME when Sync = On (13 musical divisions)

struct SyncDiv {
    const char* label;
    float beats; // duration in quarter notes
};

constexpr int kNumSyncDivs = 13;
static const SyncDiv kSyncDivs[kNumSyncDivs] = {
    { "1/32",  0.125f },
    { "1/16T", 1.f / 6.f },
    { "1/16",  0.25f },
    { "1/8T",  1.f / 3.f },
    { "1/16D", 0.375f },
    { "1/8",   0.5f },
    { "1/4T",  2.f / 3.f },
    { "1/8D",  0.75f },
    { "1/4",   1.0f },
    { "1/2T",  4.f / 3.f },
    { "1/4D",  1.5f },
    { "1/2",   2.0f },
    { "1/1",   4.0f },
};

inline int syncDivIndex(int timeStep)
{
    const int idx = (std::clamp(timeStep, 0, 127) * kNumSyncDivs) / 128;
    return std::clamp(idx, 0, kNumSyncDivs - 1);
}

inline float timeSeconds(int step, bool sync, double bpm)
{
    if (!sync) return logValue(kTimeCurve, step);
    const double safeBpm = std::clamp(bpm > 0.0 ? bpm : 120.0, 30.0, 300.0);
    const float sec = float(kSyncDivs[syncDivIndex(step)].beats * 60.0 / safeBpm);
    return std::clamp(sec, 0.005f, 1.500f);
}

// Rate-oriented sync division index: CCW (0) = slow 1/1 -> CW (127) = fast 1/32
inline int rateSyncDivIndex(int step)
{
    return (kNumSyncDivs - 1) - syncDivIndex(step);
}

inline int scanSyncDivIndex(float norm01)
{
    return rateSyncDivIndex(int(std::lround(std::clamp(norm01, 0.f, 1.f) * 127.f)));
}

inline float modClockHz(const LogCurve& c, int step, bool clocked, double bpm)
{
    if (!clocked) return logValue(c, step);
    const double safeBpm = std::clamp(bpm > 0.0 ? bpm : 120.0, 30.0, 300.0);
    const float sec = float(kSyncDivs[rateSyncDivIndex(step)].beats * 60.0 / safeBpm);
    return std::clamp(1.f / std::max(sec, 0.01f), 0.1f, 40.f);
}

inline float divHz(int divIdx, double bpm)
{
    const double safeBpm = std::clamp(bpm > 0.0 ? bpm : 120.0, 30.0, 300.0);
    const float sec = float(kSyncDivs[std::clamp(divIdx, 0, kNumSyncDivs - 1)].beats * 60.0 / safeBpm);
    return std::clamp(1.f / std::max(sec, 0.01f), 0.1f, 40.f);
}

// ---------------------------------------------------------------------------
// Bipolar FIELD (-100..+100), CELL (-100..+100), Shimmer Tone (0..100)

// FIELD: -100..0 => 24 dB LP 40 Hz..20 kHz; 0 => flat; 0..+100 => 24 dB HP 20 Hz..8 kHz
inline float fieldCutoffHz(float fieldNorm) // fieldNorm in [-1, 1]
{
    if (fieldNorm < 0.f) {
        const float u = 1.f + std::clamp(fieldNorm, -1.f, 0.f); // 0 at -1, 1 at 0
        return 40.f * std::pow(20000.f / 40.f, u);
    }
    const float u = std::clamp(fieldNorm, 0.f, 1.f); // 0 at 0, 1 at +1
    return 20.f * std::pow(8000.f / 20.f, u);
}

// CELL: bipolar frequency shift in Hz (fine detune/barber-pole near 0, ±250 Hz at extremes)
inline float cellShiftHz(float cellNorm) // cellNorm in [-1, 1]
{
    const float x = std::clamp(cellNorm, -1.f, 1.f);
    const float s = x < 0.f ? -1.f : 1.f;
    const float a = std::fabs(x);
    return s * (12.f * a + 238.f * a * a * a);
}

// Shimmer LP tone: 0..100% => 900..8000 Hz
inline float shimmerToneHz(int pct)
{
    const float u = std::clamp(float(pct), 0.f, 100.f) * 0.01f;
    return 900.f * std::pow(8000.f / 900.f, u);
}

// MIDI note + semitone offset -> Hz (A4 = 440 Hz)
inline float midiToHz(float midiNote)
{
    return 440.f * std::pow(2.f, (midiNote - 69.f) / 12.f);
}

// Soft clipper with unity slope near 0
inline float softClip(float x)
{
    return std::tanh(x);
}

} // namespace maquina::aether
