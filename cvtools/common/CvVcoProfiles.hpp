// CvVcoProfiles.hpp - CV Voice pitch tuning: the Tuning modes (Default, Manual,
// VCO profile) and the VCO profile file shared by all CV Voice instances.
// See cvtools/docs/calibration.md.
//
// The file (maquina-cv-vco.conf, next to maquina-cv.conf) has lines
//   vco 1 = 1.0123 131.2     # volts per octave, Hz at 0 V
//   vco 1 name = Mother-32
//   vco 1 socket = ES-3 1    # where it was measured
// File I/O is not real-time safe: load and save off the audio thread.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvSettings.hpp"
#include "CvSockets.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace maquina::cv {

enum class TuningMode : int { Default = 0, Manual, Vco, Count };

constexpr int kVcoProfiles = 16;

// One slot, plain values (copied to the audio thread).
struct VcoProfile {
    bool used = false;
    float voltsPerOct = 1.f;
    float hzAt0V = 130.8128f; // C3
    int socket = kSocketOff;  // measured on (option (a): profiles include the socket)
};

using VcoProfiles = std::array<VcoProfile, kVcoProfiles>;
using VcoNames = std::array<std::string, kVcoProfiles>;

// Pitch volts = nominal volts (semitones from Root Note / 12) * scale + offset.
struct PitchTuning {
    float scale = 1.f;
    float offsetVolts = 0.f;
};

inline float noteHz(float note) { return 440.f * std::exp2((note - 69.f) / 12.f); }

inline PitchTuning manualTuning(float trimCentsPerOct, float offsetCents)
{
    return {(1200.f + trimCentsPerOct) / 1200.f, offsetCents / 1200.f};
}

// tune: 0 V plays Root Note's pitch (else the scale only, the VCO's own tuning stays).
inline PitchTuning profileTuning(const VcoProfile &p, int rootNote, bool tune)
{
    if (!p.used || !(p.voltsPerOct > 0.f) || !(p.hzAt0V > 0.f)) return {};
    PitchTuning t;
    t.scale = p.voltsPerOct;
    t.offsetVolts = tune ? p.voltsPerOct * std::log2(noteHz(float(rootNote)) / p.hzAt0V) : 0.f;
    return t;
}

// The profile file sits next to the settings file: maquina-cv.conf -> maquina-cv-vco.conf.
inline std::string vcoProfilesPath(const std::string &settings = settingsPath())
{
    const std::string ext = ".conf";
    if (settings.size() >= ext.size() && settings.compare(settings.size() - ext.size(), ext.size(), ext) == 0)
        return settings.substr(0, settings.size() - ext.size()) + "-vco.conf";
    return settings + "-vco";
}

inline void parseVcoProfiles(const std::string &text, VcoProfiles &profiles, VcoNames *names = nullptr, int *errors = nullptr)
{
    profiles = {};
    if (names) *names = {};
    int bad = 0;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (const size_t hash = line.find('#'); hash != std::string::npos) line.erase(hash);
        line = trim(line);
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line.rfind("vco ", 0) != 0) { ++bad; continue; }
        std::istringstream key(trim(line.substr(4, eq - 4)));
        int slot = 0;
        std::string field;
        key >> slot;
        std::getline(key, field);
        field = trim(field);
        const std::string val = trim(line.substr(eq + 1));
        if (slot < 1 || slot > kVcoProfiles) { ++bad; continue; }
        VcoProfile &p = profiles[size_t(slot - 1)];
        if (field.empty()) {
            std::istringstream v(val);
            float vpo = 0.f, hz = 0.f;
            if ((v >> vpo >> hz) && isFiniteFloat(vpo) && isFiniteFloat(hz) && vpo > 0.05f && vpo < 20.f && hz > 0.1f && hz < 40000.f) {
                p.used = true;
                p.voltsPerOct = vpo;
                p.hzAt0V = hz;
            } else
                ++bad;
        } else if (field == "name") {
            if (names) (*names)[size_t(slot - 1)] = val;
        } else if (field == "socket") {
            const int s = socketByName(val);
            if (s > 0) p.socket = s;
            else ++bad;
        } else
            ++bad;
    }
    if (errors) *errors = bad;
}

inline std::string formatVcoProfiles(const VcoProfiles &profiles, const VcoNames &names)
{
    std::ostringstream o;
    o.precision(7);
    o << "# Maquina CV Tools VCO profiles (see cvtools/docs/calibration.md)\n"
      << "# vco N = volts per octave, Hz at 0 V\n";
    for (int i = 0; i < kVcoProfiles; ++i) {
        const VcoProfile &p = profiles[size_t(i)];
        if (!p.used) continue;
        o << "vco " << i + 1 << " = " << p.voltsPerOct << " " << p.hzAt0V << "\n";
        if (!names[size_t(i)].empty()) o << "vco " << i + 1 << " name = " << names[size_t(i)] << "\n";
        if (p.socket > 0) o << "vco " << i + 1 << " socket = " << socketName(p.socket) << "\n";
    }
    return o.str();
}

inline bool loadVcoProfiles(VcoProfiles &profiles, VcoNames *names = nullptr, const std::string &path = vcoProfilesPath(),
                            int *errors = nullptr)
{
    std::ifstream f(path);
    if (!f) {
        profiles = {};
        if (names) *names = {};
        if (errors) *errors = 0;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    parseVcoProfiles(ss.str(), profiles, names, errors);
    return true;
}

// Atomic write (temp file + rename), as saveSettings.
inline bool saveVcoProfiles(const VcoProfiles &profiles, const VcoNames &names, const std::string &path = vcoProfilesPath())
{
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << formatVcoProfiles(profiles, names);
        if (!f) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

} // namespace maquina::cv
