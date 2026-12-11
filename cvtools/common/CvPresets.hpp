// CvPresets.hpp - user presets of the CV Tools plugins (CV Voice, CV Clock,
// CV Macro), in the synths' preset format (common/Presets.hpp):
//
//   # Maquina preset
//   voice = cv-voice
//   name = Slow Pad
//   env1_attack = 850
//   glide_time = 120
//
// one file per preset in ~/.config/maquina/presets/<plugin id>/ (XDG_CONFIG_HOME;
// MAQUINA_PRESET_DIR overrides the parent folder, for tests). A preset holds
// settings only: never outputs (sockets) or tuning (each editor's presetParam).
// Parameters not in the file take their default when it is loaded.
//
// Editor side only (files, no real-time use).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace maquina::cv {

struct CvPreset {
    std::string name;
    std::string path; // the file ("" until saved)
    std::vector<std::pair<std::string, float>> values; // symbol, value
};

constexpr size_t kPresetNameMax = 32;

inline std::string cvPresetDir(const std::string &pluginId)
{
    std::string base;
    if (const char *d = std::getenv("MAQUINA_PRESET_DIR"); d && *d) base = d;
    else if (const char *x = std::getenv("XDG_CONFIG_HOME"); x && *x) base = std::string(x) + "/maquina/presets";
    else if (const char *h = std::getenv("HOME"); h && *h) base = std::string(h) + "/.config/maquina/presets";
    else base = "maquina-presets";
    return base + "/" + pluginId;
}

inline std::string trimmed(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// a preset name as typed: one line, no surrounding blanks, at most kPresetNameMax bytes
inline std::string cleanPresetName(std::string n)
{
    for (char &c : n) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    n = trimmed(n);
    if (n.size() > kPresetNameMax) {
        n.resize(kPresetNameMax);
        while (!n.empty() && (static_cast<unsigned char>(n.back()) & 0xC0) == 0x80) n.pop_back(); // no cut UTF-8
        if (!n.empty() && (static_cast<unsigned char>(n.back()) & 0xC0) == 0xC0) n.pop_back();
    }
    return n;
}

// file name of a preset name: letters, digits, - and _ kept, the rest _
inline std::string presetFileStem(const std::string &name)
{
    std::string s;
    for (unsigned char c : name) s += std::isalnum(c) || c == '-' || c == '_' ? char(c) : '_';
    if (s.empty()) s = "preset";
    return s;
}

inline bool parseCvPreset(const std::string &text, CvPreset &p)
{
    p.name.clear();
    p.values.clear();
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trimmed(line);
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trimmed(line.substr(0, eq)), val = trimmed(line.substr(eq + 1));
        if (key == "name") p.name = val;
        else if (key == "voice" || key == "category" || key == "tags") continue;
        else {
            char *end = nullptr;
            const float v = std::strtof(val.c_str(), &end);
            if (end != val.c_str()) p.values.emplace_back(key, v);
        }
    }
    return !p.name.empty();
}

inline std::string formatCvPreset(const std::string &pluginId, const CvPreset &p)
{
    std::ostringstream o;
    o << "# Maquina preset\nvoice = " << pluginId << "\nname = " << p.name << "\n";
    for (const auto &[sym, v] : p.values) {
        char b[32];
        std::snprintf(b, sizeof b, "%.7g", double(v));
        o << sym << " = " << b << "\n";
    }
    return o.str();
}

inline bool readCvPreset(const std::string &path, CvPreset &p)
{
    std::ifstream f(path);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    if (!parseCvPreset(ss.str(), p)) return false;
    p.path = path;
    return true;
}

// every preset in the folder, by name (case ignored)
inline std::vector<CvPreset> listCvPresets(const std::string &dir)
{
    std::vector<CvPreset> out;
    std::error_code ec;
    for (const auto &e : std::filesystem::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != ".maquina") continue;
        CvPreset p;
        if (readCvPreset(e.path().string(), p)) out.push_back(std::move(p));
    }
    auto lower = [](std::string s) { for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; };
    std::sort(out.begin(), out.end(), [&](const CvPreset &a, const CvPreset &b) { return lower(a.name) < lower(b.name); });
    return out;
}

// Write `p` (atomically). A preset of the same name is replaced (its file kept);
// a new one gets a free file name. Sets p.path.
inline bool saveCvPreset(const std::string &dir, const std::string &pluginId, CvPreset &p)
{
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (p.path.empty())
        for (const CvPreset &q : listCvPresets(dir))
            if (q.name == p.name) { p.path = q.path; break; }
    if (p.path.empty()) {
        const std::string stem = dir + "/" + presetFileStem(p.name);
        p.path = stem + ".maquina";
        for (int i = 2; std::filesystem::exists(p.path, ec); ++i) p.path = stem + "-" + std::to_string(i) + ".maquina";
    }
    const std::string tmp = p.path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << formatCvPreset(pluginId, p);
        if (!f) return false;
    }
    return std::rename(tmp.c_str(), p.path.c_str()) == 0;
}

// new name in the file (the file name stays: it never matters)
inline bool renameCvPreset(const std::string &dir, const std::string &pluginId, CvPreset &p, const std::string &name)
{
    CvPreset q = p;
    q.name = name;
    if (!saveCvPreset(dir, pluginId, q)) return false;
    p = q;
    return true;
}

inline bool deleteCvPreset(const CvPreset &p)
{
    std::error_code ec;
    return !p.path.empty() && std::filesystem::remove(p.path, ec);
}

} // namespace maquina::cv
