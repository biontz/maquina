// SpiceUnits.hpp - physical parameter mappings and UI readouts for Maquina Spice
// (Open303 diode-ladder TB-303 engine). Shared by SpiceHost.cpp and DrumUI.cpp.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace maquina::spice {

inline double mapExp(int v, double lo, double hi) {
    const double t = std::clamp(double(v) / 127.0, 0.0, 1.0);
    return lo * std::pow(hi / lo, t);
}

inline double mapLin(int v, double lo, double hi) {
    const double t = std::clamp(double(v) / 127.0, 0.0, 1.0);
    return lo + (hi - lo) * t;
}

inline double tuneHz(int v) {
    const double t = std::clamp(double(v), -64.0, 63.0);
    return 440.0 + (t / 64.0) * 40.0; // 400..479.4 Hz, 0 = 440.0 Hz
}
inline double cutoffHz(int v)      { return mapExp(v, 314.0, 2394.0); }
inline double resonancePct(int v)  { return mapLin(v, 0.0, 100.0); }
inline double envModPct(int v)     { return mapLin(v, 0.0, 100.0); }
inline double decayMs(int v)       { return mapExp(v, 200.0, 2000.0); }
inline double accentPct(int v)     { return mapLin(v, 0.0, 100.0); }
inline double waveformBlend(int v) { return mapLin(v, 0.0, 1.0); }
inline double slideMs(int v)       { return mapLin(v, 5.0, 250.0); }
inline double accentDecayMs(int v) { return mapExp(v, 30.0, 2000.0); }
inline double ampSustainDb(int v)  { return mapLin(v, -60.0, 0.0); }
inline double feedbackHpfHz(int v) { return mapExp(v, 20.0, 500.0); }
inline double squareDriveDb(int v) { return mapLin(v, 0.0, 60.0); }

inline bool formatValue(const char* sym, int iv, char* buf, size_t n) {
    if (!std::strcmp(sym, "tune")) {
        std::snprintf(buf, n, "%.0f Hz", tuneHz(iv));
        return true;
    }
    if (!std::strcmp(sym, "cutoff")) {
        const double hz = cutoffHz(iv);
        if (hz >= 1000.0) std::snprintf(buf, n, "%.2fk", hz / 1000.0);
        else std::snprintf(buf, n, "%.0f Hz", hz);
        return true;
    }
    if (!std::strcmp(sym, "resonance") || !std::strcmp(sym, "env_mod") || !std::strcmp(sym, "accent")) {
        std::snprintf(buf, n, "%.0f%%", mapLin(iv, 0.0, 100.0));
        return true;
    }
    if (!std::strcmp(sym, "waveform")) {
        if (iv <= 0) std::snprintf(buf, n, "SAW");
        else if (iv >= 127) std::snprintf(buf, n, "SQR");
        else std::snprintf(buf, n, "%d%%", int(std::lround(iv * 100.0 / 127.0)));
        return true;
    }
    if (!std::strcmp(sym, "decay")) {
        const double ms = decayMs(iv);
        if (ms >= 1000.0) std::snprintf(buf, n, "%.2fs", ms / 1000.0);
        else std::snprintf(buf, n, "%.0fms", ms);
        return true;
    }
    if (!std::strcmp(sym, "slide_time")) {
        std::snprintf(buf, n, "%.0fms", slideMs(iv));
        return true;
    }
    if (!std::strcmp(sym, "accent_decay")) {
        const double ms = accentDecayMs(iv);
        if (ms >= 1000.0) std::snprintf(buf, n, "%.2fs", ms / 1000.0);
        else std::snprintf(buf, n, "%.0fms", ms);
        return true;
    }
    if (!std::strcmp(sym, "amp_sustain")) {
        if (iv <= 0) std::snprintf(buf, n, "OFF");
        else std::snprintf(buf, n, "%.0fdB", ampSustainDb(iv));
        return true;
    }
    if (!std::strcmp(sym, "feedback_hpf")) {
        std::snprintf(buf, n, "%.0f Hz", feedbackHpfHz(iv));
        return true;
    }
    if (!std::strcmp(sym, "square_drive")) {
        std::snprintf(buf, n, "%.1fdB", squareDriveDb(iv));
        return true;
    }
    return false;
}

} // namespace maquina::spice
