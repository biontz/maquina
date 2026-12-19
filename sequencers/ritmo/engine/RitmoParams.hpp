// SPDX-License-Identifier: GPL-3.0-only
// RitmoParams.hpp - Maquina Ritmo's parameters: one table for the plugin (ports, in
// groups of four = one Zynthian page each) and for ritmo_export (key=value by symbol),
// so a captured clip is rendered from exactly the settings the plugin plays.
#pragma once

#include <cstdio>
#include <cstring>

#include "RitmoEngine.hpp"

namespace ritmo {

enum ParamKind { kFloat, kInt, kToggle, kEnum };

struct ParamDef {
    char symbol[24];
    char name[32];
    float min, max, def;
    ParamKind kind;
    const char* unit;
    const char* const* labels; // kEnum: nullptr-terminated
    int group;
};

enum ClockSource { kClockAuto, kClockHost, kClockMidi, kClockInternal };
enum CaptureTo { kCaptureNextEmpty, kCaptureSelected };

static const char* const kClockLabels[] = {"Auto", "Host", "MIDI clock", "Internal", nullptr};
static const char* const kDivLabels[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", nullptr};
static const int kStepsPerBeat[] = {1, 2, 3, 4, 6, 8};
static const char* const kModeLabels[] = {"Grow", "Map", nullptr};
static const char* const kBaseLabels[] = {"Straight", "Mirror", "Turned", "Anticipate", "Clave", nullptr};
static const char* const kFillLabels[] = {"Off", "Every 2", "Every 4", "Every 8", "Every 16", nullptr};
static const char* const kTomModeLabels[] = {"Scale", "GM kit", nullptr};
static const char* const kRoleLabels[] = {"Kick", "Snare", "Closed hat", "Open hat", "Tom", "Crash", "Clap", "Perc", nullptr};
static const char* const kVelShapeLabels[] = {"Flat", "Downbeats", "Offbeats", "Ramp up", "Ramp down", "Triangle",
                                              "Every 3", "Random steps", nullptr};
static const char* const kRollHitsLabels[] = {"2", "3", "4", "6", "Mixed", nullptr};
static const char* const kRollPlaceLabels[] = {"Anywhere", "Loop end", "Fills only", nullptr};
static const char* const kCaptureToLabels[] = {"Next empty row", "Selected row", nullptr};
static const char* const kCaptureBarsLabels[] = {"Auto", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", nullptr};

static const char* const kGroups[][2] = {
    {"clock", "Clock"}, {"groove", "Groove"}, {"shape", "Shape"}, {"seed", "Seed"}, {"map", "Map"},
    {"track1", "Track 1"}, {"track2", "Track 2"}, {"track3", "Track 3"}, {"track4", "Track 4"},
    {"track5", "Track 5"}, {"track6", "Track 6"}, {"track7", "Track 7"}, {"track8", "Track 8"},
    {"roles1", "Roles 1-4"}, {"roles2", "Roles 5-8"},
    {"vel1", "T1 Velocity"}, {"vel2", "T2 Velocity"}, {"vel3", "T3 Velocity"}, {"vel4", "T4 Velocity"},
    {"vel5", "T5 Velocity"}, {"vel6", "T6 Velocity"}, {"vel7", "T7 Velocity"}, {"vel8", "T8 Velocity"},
    {"rolls1", "Rolls 1-4"}, {"rolls2", "Rolls 5-8"}, {"rollshape", "Roll shape"},
    {"toms", "Toms & MIDI"}, {"capture", "Capture"},
};
constexpr int kNumGroups = int(sizeof kGroups / sizeof kGroups[0]);

enum Param {
    pClockSource, pTempo, pDivision, pRun,
    pMode, pLength, pSwing, pGate,
    pEnergy, pEvolve, pChaos, pAccent,
    pBranch, pVariation, pBase, pVelocity,
    pMapX, pMapY, pFill, pAutoFill,
    pTrack0,                                   // density, synco, note, channel per track
    pRole0 = pTrack0 + 4 * kNumTracks,
    pVel0 = pRole0 + kNumTracks,               // shape, depth, length, humanize per track
    pRoll0 = pVel0 + 4 * kNumTracks,           // roll chance per track
    pRollHits = pRoll0 + kNumTracks, pRollRamp, pRollPlace, pRollBuild,
    pTomPitches, pTomMode, pChoke, pThru,
    pCapture, pCaptureTo, pCaptureBars, pChaosSeed,
    kNumParams
};

class ParamTable {
public:
    ParamDef def[kNumParams];

    ParamTable()
    {
        int g = 0, i = 0;
        auto add = [&](const char* sym, const char* name, float lo, float hi, float d, ParamKind k,
                       const char* unit = "", const char* const* labels = nullptr) {
            ParamDef& p = def[i];
            copy(p.symbol, sizeof p.symbol, sym);
            copy(p.name, sizeof p.name, name);
            p.min = lo; p.max = hi; p.def = d; p.kind = k; p.unit = unit; p.labels = labels; p.group = g;
            if (++i % 4 == 0) ++g;
        };
        add("clock_source", "Clock", 0, 3, 0, kEnum, "", kClockLabels);
        add("tempo", "Tempo", 40, 240, 120, kFloat, "BPM");
        add("division", "Step", 0, 5, 3, kEnum, "", kDivLabels);
        add("run", "Run", 0, 1, 0, kToggle);
        add("mode", "Mode", 0, 1, 0, kEnum, "", kModeLabels);
        add("length", "Length", 2, 32, 16, kInt, "steps");
        add("swing", "Swing", 50, 90, 50, kFloat, "%");
        add("gate", "Gate", 5, 100, 25, kFloat, "%");
        add("energy", "Energy", 0, 100, 0, kFloat, "%");
        add("evolve", "Evolve", 0, 100, 0, kFloat, "%");
        add("chaos", "Chaos", 0, 100, 0, kFloat, "%");
        add("accent", "Accent", 0, 100, 50, kFloat, "%");
        add("branch", "Branch", 0, 127, 0, kInt);
        add("variation", "Variation", 0, 127, 0, kInt);
        add("base", "Base", 0, 4, 0, kEnum, "", kBaseLabels);
        add("velocity", "Velocity", 1, 127, 110, kInt);
        add("map_x", "Map X", 0, 100, 50, kFloat, "%");
        add("map_y", "Map Y", 0, 100, 50, kFloat, "%");
        add("fill", "Fill", 0, 1, 0, kToggle);
        add("auto_fill", "Auto fill", 0, 4, 0, kEnum, "", kFillLabels);
        const Settings s;
        static char syms[kNumTracks][4][16], names[kNumTracks][4][24];
        for (int t = 0; t < kNumTracks; ++t) {
            static const char* const what[4] = {"density", "synco", "note", "channel"};
            static const char* const nm[4] = {"Density", "Synco", "Note", "Channel"};
            for (int w = 0; w < 4; ++w) {
                std::snprintf(syms[t][w], sizeof syms[t][w], "t%d_%s", t + 1, what[w]);
                std::snprintf(names[t][w], sizeof names[t][w], "T%d %s", t + 1, nm[w]);
            }
            add(syms[t][0], names[t][0], 0, 100, s.track[t].density * 100.f, kFloat, "%");
            add(syms[t][1], names[t][1], 0, 100, s.track[t].synco * 100.f, kFloat, "%");
            add(syms[t][2], names[t][2], 0, 127, s.track[t].note, kInt);
            add(syms[t][3], names[t][3], 1, 16, float(s.track[t].channel + 1), kInt);
        }
        for (int t = 0; t < kNumTracks; ++t) {
            char sym[16], name[24];
            std::snprintf(sym, sizeof sym, "t%d_role", t + 1);
            std::snprintf(name, sizeof name, "T%d Role", t + 1);
            add(sym, name, 0, kNumRoles - 1, float(s.track[t].role), kEnum, "", kRoleLabels);
        }
        for (int t = 0; t < kNumTracks; ++t) {
            char sym[4][16], name[4][24];
            static const char* const what[4] = {"vshape", "vdepth", "vlength", "humanize"};
            static const char* const nm[4] = {"Vel shape", "Vel depth", "Vel length", "Humanize"};
            for (int w = 0; w < 4; ++w) {
                std::snprintf(sym[w], sizeof sym[w], "t%d_%s", t + 1, what[w]);
                std::snprintf(name[w], sizeof name[w], "T%d %s", t + 1, nm[w]);
            }
            add(sym[0], name[0], 0, kNumVelShapes - 1, float(s.track[t].velShape), kEnum, "", kVelShapeLabels);
            add(sym[1], name[1], 0, 100, s.track[t].velDepth * 100.f, kFloat, "%");
            add(sym[2], name[2], 1, 32, float(s.track[t].velLength), kInt, "steps");
            add(sym[3], name[3], 0, 100, s.track[t].humanize * 100.f, kFloat, "%");
        }
        for (int t = 0; t < kNumTracks; ++t) {
            char sym[16], name[24];
            std::snprintf(sym, sizeof sym, "t%d_roll", t + 1);
            std::snprintf(name, sizeof name, "T%d Rolls", t + 1);
            add(sym, name, 0, 100, s.track[t].roll * 100.f, kFloat, "%");
        }
        add("roll_hits", "Roll hits", 0, kNumRollHits - 1, float(s.rollHits), kEnum, "", kRollHitsLabels);
        add("roll_ramp", "Roll ramp", 0, 100, s.rollRamp * 100.f, kFloat, "%");
        add("roll_place", "Rolls where", 0, kNumRollPlaces - 1, float(s.rollPlace), kEnum, "", kRollPlaceLabels);
        add("roll_build", "Build up", 0, 1, s.rollBuild ? 1.f : 0.f, kToggle);
        add("tom_pitches", "Tom pitches", 1, 5, 3, kInt);
        add("tom_mode", "Tom notes", 0, 1, 0, kEnum, "", kTomModeLabels);
        add("choke", "Hat choke", 0, 1, 1, kToggle);
        add("midi_thru", "MIDI thru", 0, 1, 1, kToggle);
        // Capture: any change of "capture" asks the Zynthian (the zynmcp bridge) to write
        // clips; the plugin itself only plays with the chaos seed
        add("capture", "Capture", 0, 1, 0, kToggle);
        add("capture_to", "Capture to", 0, 1, 0, kEnum, "", kCaptureToLabels);
        add("capture_bars", "Capture bars", 0, 5, 0, kEnum, "", kCaptureBarsLabels);
        add("chaos_seed", "Chaos seed", 0, 127, 1, kInt);
    }

    static void copy(char* dst, size_t size, const char* src)
    {
        size_t n = 0;
        for (; n + 1 < size && src[n]; ++n) dst[n] = src[n];
        dst[n] = '\0';
    }

    int find(const char* symbol) const
    {
        for (int i = 0; i < kNumParams; ++i)
            if (!std::strcmp(def[i].symbol, symbol)) return i;
        return -1;
    }
};

inline const ParamTable& params()
{
    static const ParamTable t;
    return t;
}

// The engine settings from parameter values (indexed by Param)
inline void applyParams(const float* v, Settings& s)
{
    auto i = [&](int p) { return int(v[p] + 0.5f); };
    auto pc = [&](int p) { return v[p] * 0.01f; };
    s.mode = i(pMode);
    s.length = i(pLength);
    s.swing = pc(pSwing);
    s.gate = pc(pGate);
    s.energy = pc(pEnergy);
    s.evolve = pc(pEvolve);
    s.chaos = pc(pChaos);
    s.accent = pc(pAccent);
    s.branch = i(pBranch);
    s.variation = i(pVariation);
    s.basePattern = i(pBase);
    s.velocity = v[pVelocity];
    s.mapX = pc(pMapX);
    s.mapY = pc(pMapY);
    s.fill = v[pFill] >= 0.5f;
    s.autoFill = i(pAutoFill);
    for (int t = 0; t < kNumTracks; ++t) {
        const int b = pTrack0 + 4 * t;
        s.track[t].density = pc(b);
        s.track[t].synco = pc(b + 1);
        s.track[t].note = uint8_t(std::max(0, std::min(127, i(b + 2))));
        s.track[t].channel = uint8_t(std::max(0, std::min(15, i(b + 3) - 1)));
        s.track[t].role = std::max(0, std::min(kNumRoles - 1, i(pRole0 + t)));
        const int vb = pVel0 + 4 * t;
        s.track[t].velShape = std::max(0, std::min(kNumVelShapes - 1, i(vb)));
        s.track[t].velDepth = pc(vb + 1);
        s.track[t].velLength = std::max(1, std::min(kMaxLength, i(vb + 2)));
        s.track[t].humanize = pc(vb + 3);
        s.track[t].roll = pc(pRoll0 + t);
    }
    s.rollHits = std::max(0, std::min(kNumRollHits - 1, i(pRollHits)));
    s.rollRamp = pc(pRollRamp);
    s.rollPlace = std::max(0, std::min(kNumRollPlaces - 1, i(pRollPlace)));
    s.rollBuild = v[pRollBuild] >= 0.5f;
    s.tomPitches = i(pTomPitches);
    s.tomMode = i(pTomMode);
    s.choke = v[pChoke] >= 0.5f;
}

// Chaos noise seed from the "Chaos seed" parameter (the plugin and captured clips agree)
inline uint32_t chaosSeedOf(const float* v) { return hash(uint32_t(int(v[pChaosSeed] + 0.5f)), 0xC4A05u); }

} // namespace ritmo
