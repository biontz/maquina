// ArrayUnits.hpp - physical units, curves, and label helpers for Maquina Array
// (clean-room granular / delay / reverb / wavetable processor inspired by
// Mutable Instruments Beads).
//
// Shared by ArrayEngine, ArrayHost, and DrumUI (header-only, no heavy deps).
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace maquina::array_dsp {

constexpr int kNumQualities = 4;
constexpr int kNumSeedModes = 3;
constexpr int kNumSources = 3;
constexpr int kNumWtBanks = 8;

inline const char* const kQualityNames[kNumQualities] = {
    "Cold", "Sunny", "Scorched", "Bright"
};

inline const char* const kSeedModeNames[kNumSeedModes] = {
    "Latched", "Gated", "Trigger"
};

inline const char* const kSourceNames[kNumSources] = {
    "Audio", "Wavetable", "Both"
};

inline const char* const kWtBankNames[kNumWtBanks] = {
    "Harmonics", "Formants", "Digital", "Organ",
    "Vowels", "Waves", "Sweep", "Chaos"
};

// Musical beat divisions for Sync = On (in beats, where 1.0 = quarter note)
constexpr int kNumSyncDivs = 12;
inline constexpr float kSyncDivBeats[kNumSyncDivs] = {
    0.125f,          // 1/32
    1.0f / 6.0f,     // 1/16T
    0.25f,           // 1/16
    1.0f / 3.0f,     // 1/8T
    0.5f,            // 1/8
    0.75f,           // 1/8D
    2.0f / 3.0f,     // 1/4T
    1.0f,            // 1/4
    1.5f,            // 1/4D
    2.0f,            // 1/2
    4.0f,            // 1/1
    8.0f,            // 2/1
};

inline const char* const kSyncDivNames[kNumSyncDivs] = {
    "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/8D",
    "1/4T", "1/4", "1/4D", "1/2", "1/1", "2/1"
};

// Map size parameter (0..127) to grain duration (seconds) & playback direction.
//   0..51   : reverse grains, 2.50 s down to 0.030 s
//   52..126 : forward grains, 0.030 s up to 4.00 s
//   127     : infinity (continuous Delay / Beat-Slicer mode)
inline bool sizeIsDelay(float size01) { return size01 >= 126.5f / 127.0f; }

inline float sizeToSeconds(int sizeInt, bool& reverse, bool& delayMode)
{
    sizeInt = std::clamp(sizeInt, 0, 127);
    if (sizeInt >= 127) {
        reverse = false;
        delayMode = true;
        return 0.0f;
    }
    delayMode = false;
    if (sizeInt < 52) {
        reverse = true;
        const float u = float(51 - sizeInt) / 51.0f; // 0 at 51 (short), 1 at 0 (long)
        return 0.030f * std::pow(2.50f / 0.030f, u);
    }
    reverse = false;
    const float u = float(sizeInt - 52) / 74.0f; // 0 at 52 (30 ms), 1 at 126 (4.0 s)
    return 0.030f * std::pow(4.00f / 0.030f, u);
}

// Map density parameter (-64..+63) to grain trigger frequency (Hz).
//   0      : 0.75 Hz (or single grain per trigger in Trigger/Gated)
//   -64..-1: regular/periodic rate, 1.0 Hz .. 110 Hz
//   +1..+63: randomized/Poisson rate, 1.0 Hz .. 110 Hz
inline float densityToHz(int densityInt)
{
    const int d = std::clamp(densityInt, -64, 63);
    if (d == 0) return 0.75f;
    const float u = std::abs(float(d)) / (d < 0 ? 64.0f : 63.0f);
    return 1.0f * std::pow(110.0f, u);
}

// Map time parameter (0..127) to sync division index (0..11)
inline int timeToSyncDiv(int timeInt)
{
    const int t = std::clamp(timeInt, 0, 127);
    return std::clamp((t * kNumSyncDivs) / 128, 0, kNumSyncDivs - 1);
}

// Human-readable readout for DrumUI. Returns true if formatted.
inline bool formatValue(const char* symbol, int iv, char* buf, size_t n)
{
    if (!symbol || !buf || n == 0) return false;

    if (!std::strcmp(symbol, "time")) {
        const float pct = float(std::clamp(iv, 0, 127)) * (100.0f / 127.0f);
        std::snprintf(buf, n, "%.0f%%", pct);
        return true;
    }
    if (!std::strcmp(symbol, "density")) {
        if (iv == 0) {
            std::snprintf(buf, n, "1x / 0");
            return true;
        }
        const float hz = densityToHz(iv);
        const char mode = iv < 0 ? 'R' : '~'; // R = regular, ~ = random
        if (hz < 10.0f) std::snprintf(buf, n, "%c %.1f Hz", mode, hz);
        else std::snprintf(buf, n, "%c %.0f Hz", mode, hz);
        return true;
    }
    if (!std::strcmp(symbol, "size")) {
        bool rev = false, del = false;
        const float sec = sizeToSeconds(iv, rev, del);
        if (del) {
            std::snprintf(buf, n, "DELAY \xe2\x88\x9e");
            return true;
        }
        const char* pfx = rev ? "REV " : "";
        if (sec < 1.0f) std::snprintf(buf, n, "%s%.0f ms", pfx, sec * 1000.0f);
        else std::snprintf(buf, n, "%s%.2f s", pfx, sec);
        return true;
    }
    if (!std::strcmp(symbol, "shape")) {
        const int v = std::clamp(iv, 0, 127);
        if (v < 16) std::snprintf(buf, n, "Box %d%%", (v * 100) / 127);
        else if (v < 56) std::snprintf(buf, n, "Perc %d%%", (v * 100) / 127);
        else if (v < 100) std::snprintf(buf, n, "Bell %d%%", (v * 100) / 127);
        else std::snprintf(buf, n, "Rev %d%%", (v * 100) / 127);
        return true;
    }
    if (!std::strcmp(symbol, "pitch")) {
        if (iv == 0) std::snprintf(buf, n, "0 st");
        else std::snprintf(buf, n, "%+d st", iv);
        return true;
    }
    if (!std::strcmp(symbol, "rand_time") || !std::strcmp(symbol, "rand_size") ||
        !std::strcmp(symbol, "rand_shape") || !std::strcmp(symbol, "rand_pitch")) {
        if (iv == 0) {
            std::snprintf(buf, n, "Off");
            return true;
        }
        const int pct = iv < 0 ? (-iv * 100) / 64 : (iv * 100) / 63;
        std::snprintf(buf, n, "%s %d%%", iv < 0 ? "Pk" : "Un", pct);
        return true;
    }
    if (!std::strcmp(symbol, "feedback") || !std::strcmp(symbol, "dry_wet") ||
        !std::strcmp(symbol, "reverb") || !std::strcmp(symbol, "stereo")) {
        const float pct = float(std::clamp(iv, 0, 127)) * (100.0f / 127.0f);
        std::snprintf(buf, n, "%.0f%%", pct);
        return true;
    }
    if (!std::strcmp(symbol, "in_gain")) {
        std::snprintf(buf, n, "%+d dB", iv);
        return true;
    }
    return false;
}

} // namespace maquina::array_dsp
