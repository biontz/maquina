// CvSettings.hpp - the hardware setup file shared by all Maquina CV Tools plugins.
//
// Plain "key = value" lines, so it is easy to edit by hand over SSH:
//
//   # Maquina CV Tools
//   es5_pair = 7/8          # ES-3 pair feeding the ES-5 (ES-5 jumper), or "none"
//   esx8gt_header = 2       # ES-5 connector GT1..GT6 of the ESX-8GT, 0 = none
//   esx8cv_header = 4       # ES-5 connector of the ESX-8CV, 0 = none
//   es5_safe_mode = 1       # 1: GT3/GT6 unused, survives any host conversion
//   gate_msb_first = 0      # bit order of 8 gates in a connector byte
//   esx8cv_wide_range = 0   # 1: ESX-8CV range jumper fitted (about +-9.3 V)
//   cv_gate_volts = 5       # level when a CV socket is used as a gate
//   cal ES-3 1 = 9.98 0.012 # volts per unit, offset volts (calibration)
//
// Where: $MAQUINA_CV_CONF, else /zynthian/config/maquina-cv.conf on Zynthian,
// else $XDG_CONFIG_HOME/maquina-cv.conf or ~/.config/maquina-cv.conf.
// Not real-time safe (file I/O): load in the plugin constructor / activate().
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvSockets.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>

namespace maquina::cv {

inline std::string settingsPath()
{
    if (const char *p = std::getenv("MAQUINA_CV_CONF"); p && *p) return p;
    struct stat st{};
    if (stat("/zynthian/config", &st) == 0 && S_ISDIR(st.st_mode)) return "/zynthian/config/maquina-cv.conf";
    if (const char *x = std::getenv("XDG_CONFIG_HOME"); x && *x) return std::string(x) + "/maquina-cv.conf";
    if (const char *h = std::getenv("HOME"); h && *h) return std::string(h) + "/.config/maquina-cv.conf";
    return "maquina-cv.conf";
}

inline std::string trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

inline int socketByName(const std::string &name)
{
    for (int s = 1; s < kNumSockets; ++s)
        if (socketName(s) == name) return s;
    return -1;
}

// Parse settings text. Unknown keys and bad lines are skipped; `errors` counts them.
inline HardwareSetup parseSettings(const std::string &text, int *errors = nullptr)
{
    HardwareSetup hw;
    int bad = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (const size_t hash = line.find('#'); hash != std::string::npos) line.erase(hash);
        line = trim(line);
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) { ++bad; continue; }
        const std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        const auto num = [&](float &out) { char *end = nullptr; const float f = std::strtof(val.c_str(), &end); if (end == val.c_str() || !isFiniteFloat(f)) return false; out = f; return true; };
        const auto integer = [&](int lo, int hi, int &out) { float f; if (!num(f) || f < lo || f > hi || f != int(f)) return false; out = int(f); return true; };
        bool ok = true;
        if (key == "es5_pair") {
            if (val == "none") hw.es5Pair = -1;
            else if (val == "1/2") hw.es5Pair = 0;
            else if (val == "3/4") hw.es5Pair = 1;
            else if (val == "5/6") hw.es5Pair = 2;
            else if (val == "7/8") hw.es5Pair = 3;
            else ok = false;
        } else if (key == "esx8gt_header") ok = integer(0, 6, hw.esx8GtHeader);
        else if (key == "esx8cv_header") ok = integer(0, 6, hw.esx8CvHeader);
        else if (key == "es5_safe_mode") { int b = 0; ok = integer(0, 1, b); hw.es5SafeMode = b; }
        else if (key == "gate_msb_first") { int b = 0; ok = integer(0, 1, b); hw.gateMsbFirst = b; }
        else if (key == "esx8cv_wide_range") { int b = 0; ok = integer(0, 1, b); hw.esx8CvWideRange = b; }
        else if (key == "cv_gate_volts") ok = num(hw.cvGateVolts) && hw.cvGateVolts > 0.f && hw.cvGateVolts <= 10.f;
        else if (key.rfind("cal ", 0) == 0) {
            const int s = socketByName(trim(key.substr(4)));
            std::istringstream v(val);
            SocketCal c;
            ok = s > 0 && socketInfo(s).kind == SocketKind::Cv && (v >> c.voltsPerUnit >> c.offsetVolts) && isFiniteFloat(c.voltsPerUnit)
                && isFiniteFloat(c.offsetVolts) && c.voltsPerUnit > 0.f;
            if (ok) hw.cal[size_t(s)] = c;
        } else ok = false;
        if (!ok) ++bad;
    }
    if (errors) *errors = bad;
    return hw;
}

inline std::string formatSettings(const HardwareSetup &hw)
{
    static const char *pairs[] = {"1/2", "3/4", "5/6", "7/8"};
    std::ostringstream o;
    o << "# Maquina CV Tools hardware setup (see cvtools/common/CvSettings.hpp)\n"
      << "es5_pair = " << (hw.es5Pair >= 0 && hw.es5Pair < 4 ? pairs[hw.es5Pair] : "none") << "\n"
      << "esx8gt_header = " << hw.esx8GtHeader << "\n"
      << "esx8cv_header = " << hw.esx8CvHeader << "\n"
      << "es5_safe_mode = " << int(hw.es5SafeMode) << "\n"
      << "gate_msb_first = " << int(hw.gateMsbFirst) << "\n"
      << "esx8cv_wide_range = " << int(hw.esx8CvWideRange) << "\n"
      << "cv_gate_volts = " << hw.cvGateVolts << "\n";
    for (int s = 1; s < kNumSockets; ++s)
        if (hw.cal[size_t(s)].voltsPerUnit > 0.f)
            o << "cal " << socketName(s) << " = " << hw.cal[size_t(s)].voltsPerUnit << " " << hw.cal[size_t(s)].offsetVolts << "\n";
    return o.str();
}

// Load the settings file; defaults (ES-5 on 7/8, no expanders) if it is missing.
inline HardwareSetup loadSettings(const std::string &path = settingsPath(), int *errors = nullptr)
{
    std::ifstream f(path);
    if (!f) {
        if (errors) *errors = 0;
        return {};
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return parseSettings(ss.str(), errors);
}

// Write atomically (temp file + rename), so a plugin never reads half a file.
inline bool saveSettings(const HardwareSetup &hw, const std::string &path = settingsPath())
{
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << formatSettings(hw);
        if (!f) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

} // namespace maquina::cv
