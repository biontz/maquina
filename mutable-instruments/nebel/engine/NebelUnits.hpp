// NebelUnits.hpp - mode-aware knob labels and unit formatting for Maquina Nebel
// (Mutable Instruments Clouds + Parasites + Kammerl Superparasites firmware).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace maquina::nebel {

constexpr int kNumModes = 8;

inline const char* const kModeNames[kNumModes] = {
    "Granular", "Stretch", "Loop Delay", "Spectral",
    "Oliverb", "Resonestor", "Beat Repeat", "Spec Cloud"
};

inline const char* const kModeShort[kNumModes] = {
    "Gran", "Strch", "Delay", "Spec",
    "Olivb", "Reson", "BeatR", "SpCld"
};

// Mode-specific panel labels for the 9 main Clouds / Supercell knobs
inline const char* modeKnobLabel(int mode, const char* symbol, const char* fallback)
{
    mode = std::clamp(mode, 0, kNumModes - 1);
    if (!symbol) return fallback;

    // 0: Granular, 1: Stretch, 2: Loop Delay, 3: Spectral, 4: Oliverb, 5: Resonestor, 6: Beat Repeat, 7: Spec Cloud
    if (!std::strcmp(symbol, "position")) {
        static const char* const k[8] = {
            "Position", "Position", "Delay Time", "Position",
            "Pre-Delay", "Timbre", "Slice Pos", "Position"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "size")) {
        static const char* const k[8] = {
            "Size", "Win Size", "Pitch Win", "Warp",
            "Room Size", "Chord", "Slice Size", "Size"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "pitch")) {
        static const char* const k[8] = {
            "Pitch", "Pitch", "Pitch", "Pitch",
            "Shimmer", "Pitch", "Pitch", "Pitch"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "density")) {
        static const char* const k[8] = {
            "Density", "Diffusion", "Diffusion", "Refresh",
            "Decay", "Decay", "Size Mod", "Density"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "texture")) {
        static const char* const k[8] = {
            "Texture", "Filter", "Filter", "Quantize",
            "Damp / Tone", "Damp", "Slice Mod", "Texture"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "dry_wet")) {
        static const char* const k[8] = {
            "Dry / Wet", "Dry / Wet", "Dry / Wet", "Dry / Wet",
            "Dry / Wet", "Drive", "Prob", "Dry / Wet"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "stereo")) {
        static const char* const k[8] = {
            "Stereo", "Pan / Mix", "Ping-Pong", "Stereo",
            "Diffusion", "Stereo", "Clk Div", "Stereo"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "feedback")) {
        static const char* const k[8] = {
            "Feedback", "Feedback", "Feedback", "Feedback",
            "Mod Rate", "Harmonic", "Pitch Mode", "Feedback"
        };
        return k[mode];
    }
    if (!std::strcmp(symbol, "reverb")) {
        static const char* const k[8] = {
            "Reverb", "Reverb", "Reverb", "Reverb",
            "Mod Depth", "Spread", "Dist / FB", "Reverb"
        };
        return k[mode];
    }
    return fallback;
}

inline bool formatValue(const char* symbol, int iv, char* buf, size_t n)
{
    if (!symbol || !buf || n == 0) return false;
    if (!std::strcmp(symbol, "pitch")) {
        if (iv == 0) std::snprintf(buf, n, "0 st");
        else std::snprintf(buf, n, "%+d st", iv);
        return true;
    }
    if (!std::strcmp(symbol, "in_gain")) {
        std::snprintf(buf, n, "%+d dB", iv);
        return true;
    }
    if (!std::strcmp(symbol, "position") || !std::strcmp(symbol, "size") ||
        !std::strcmp(symbol, "density") || !std::strcmp(symbol, "texture") ||
        !std::strcmp(symbol, "dry_wet") || !std::strcmp(symbol, "stereo") ||
        !std::strcmp(symbol, "feedback") || !std::strcmp(symbol, "reverb")) {
        const float pct = float(std::clamp(iv, 0, 127)) * (100.0f / 127.0f);
        std::snprintf(buf, n, "%.0f%%", pct);
        return true;
    }
    return false;
}

} // namespace maquina::nebel
