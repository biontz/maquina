// SPDX-License-Identifier: GPL-3.0-only
// RitmoEngine.hpp - Maquina Ritmo: a semi-random drum pattern generator.
//
// Eight tracks, each with a role (kick, snare, hats, tom, crash, clap, perc) that
// decides where its hits go, its own note and MIDI channel. Two ways to make a
// groove, then the same macros on top:
//
//  * Grow (after Omnitone Rhythmi): every drum has a Density (how many hits) and a
//    Synco (how many of them fall between the steps instead of on them). A Base
//    pattern decides the order in which hits enter as density rises, a Branch
//    number gives a family of related grooves (0 = textbook), Evolve walks away
//    from that root rhythm and back (fully down = the root again), Variation picks
//    which way it walks.
//  * Map (after Mutable Instruments Grids): kick, snare and hats read the Grids drum
//    map at X/Y (clap reads the snare part); Density works as on Grids. Synco adds
//    hits between the steps. Tom, crash and perc always grow.
//
//  Macros: Energy pushes kick and snare early in the loop and toms late (fills,
//  falling in pitch); from 75 % the loop starts with crash + kick and Synco drifts
//  towards 50/50. Chaos is Grids' randomness: new every loop, never stored.
//  Fill / Auto fill add energy for one loop.
//
// No DPF here: RitmoEngine is driven with a position in steps (see Sequencer).
// Maquina Ritmo is not affiliated with Omnitone or Mutable Instruments.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "GridsMap.hpp"

namespace ritmo {

enum Role { kKick, kSnare, kClosedHat, kOpenHat, kTom, kCrash, kClap, kPerc, kNumRoles };
constexpr int kNumTracks = 8;
enum Mode { kModeGrow, kModeMap };
// Velocity shapes: a small CV sequence per track over its own length (steps), so it can run
// against the loop; Random = a fixed random sequence per Variation
enum VelShape { kVelFlat, kVelDownbeats, kVelOffbeats, kVelRampUp, kVelRampDown, kVelTriangle, kVelEvery3,
                kVelRandom, kNumVelShapes };
enum TomMode { kTomScale, kTomKit };

constexpr int kMaxLength = 32;            // steps per loop
constexpr int kNumBasePatterns = 5;
constexpr int kMaxTomPitches = 5;

struct TrackSettings {
    int role = kKick;
    float density = 0.f;                  // 0..1
    float synco = 0.f;                    // 0..1: share of hits between the steps
    uint8_t note = 36;
    uint8_t channel = 9;                  // 0..15
    int velShape = kVelFlat;
    float velDepth = 0.f;                 // 0..1: how far the shape pulls velocity down
    int velLength = 16;                   // 1..32 steps
    float humanize = 0.f;                 // 0..1: random velocity, new every loop (+-30 at full)
    float roll = 0.f;                     // 0..1: chance that a hit becomes a roll (ratchet)
};

enum RollHits { kRoll2, kRoll3, kRoll4, kRoll6, kRollMixed, kNumRollHits };
enum RollPlace { kRollAnywhere, kRollLoopEnd, kRollFills, kNumRollPlaces };

struct Settings {
    int mode = kModeGrow;
    int length = 16;                      // 2..32 steps
    float swing = 0.5f;                   // 0.5 (none) .. 0.9
    float gate = 0.25f;                   // note length, fraction of a step
    float energy = 0.f, evolve = 0.f, chaos = 0.f, accent = 0.5f; // 0..1
    int branch = 0, variation = 0;        // 0..127
    int basePattern = 0;                  // 0..4
    float velocity = 100.f;               // 1..127, accented hits
    float mapX = 0.5f, mapY = 0.5f;       // 0..1
    bool fill = false;
    int autoFill = 0;                     // 0 off, 1..4: last loop of 2 / 4 / 8 / 16
    int tomPitches = 3;                   // 1..5
    int tomMode = kTomScale;
    bool choke = true;                    // an open hat replaces a closed one
    int rollHits = kRoll3;                // hits per roll
    float rollRamp = 0.6f;                // 0..1: the roll starts this much softer and climbs
    int rollPlace = kRollAnywhere;
    bool rollBuild = false;               // crescendo over the last quarter of the loop
    TrackSettings track[kNumTracks];

    // track n starts as role n: kick snare closed-hat open-hat tom crash clap perc (GM notes)
    Settings()
    {
        static const uint8_t notes[kNumTracks] = {36, 38, 42, 46, 45, 49, 39, 37};
        static const float dens[kNumTracks] = {0.25f, 0.125f, 0.75f, 0.25f, 0.f, 0.f, 0.f, 0.f};
        static const float sync[kNumTracks] = {0.f, 0.f, 0.f, 0.f, 0.3f, 0.f, 0.f, 0.5f};
        static const int vshape[kNumTracks] = {kVelFlat, kVelFlat, kVelDownbeats, kVelFlat, kVelFlat, kVelFlat, kVelFlat, kVelFlat};
        static const float vdepth[kNumTracks] = {0.f, 0.f, 0.35f, 0.f, 0.f, 0.f, 0.f, 0.f};
        static const float human[kNumTracks] = {0.f, 0.f, 0.15f, 0.1f, 0.f, 0.1f, 0.f, 0.f};
        for (int t = 0; t < kNumTracks; ++t) {
            track[t].role = t;
            track[t].note = notes[t];
            track[t].density = dens[t];
            track[t].synco = sync[t];
            track[t].velShape = vshape[t];
            track[t].velDepth = vdepth[t];
            track[t].humanize = human[t];
        }
    }
};

// ---- deterministic noise
inline uint32_t hash(uint32_t a, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= (d + 0x27D4EB2Fu) * 0x9E3779B1u;
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}
inline float u01(uint32_t h) { return float(h >> 8) * (1.f / 16777216.f); }
inline float s11(uint32_t h) { return u01(h) * 2.f - 1.f; }
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

// A hit: velocity 0 = none
struct Hit {
    uint8_t vel = 0;
    uint8_t note = 0;
    uint8_t roll = 1;                     // hits in this step (a roll: >1, velocity climbing to vel)
    uint8_t rollStart = 0;                // a roll's first velocity
};

// One loop of hits: slot 2k = on step k, slot 2k+1 = between step k and k+1
struct Pattern {
    int length = 16;
    Hit hit[2 * kMaxLength][kNumTracks];
};

class PatternGenerator {
public:
    // Fill `out` for loop number `loop`; chaosSeed changes the Chaos noise per run
    static void compute(const Settings& s, uint32_t loop, uint32_t chaosSeed, Pattern& out)
    {
        const int L = std::max(2, std::min(kMaxLength, s.length));
        out.length = L;
        std::memset(out.hit, 0, sizeof out.hit);

        static const int kFillEvery[5] = {0, 2, 4, 8, 16};
        const int every = kFillEvery[std::max(0, std::min(4, s.autoFill))];
        const bool fill = s.fill || (every > 0 && (loop + 1) % uint32_t(every) == 0);
        const float energy = clampf(s.energy + (fill ? 0.5f : 0.f), 0.f, 1.f);
        const bool red = energy >= 0.75f;
        const uint8_t mx = uint8_t(clampf(s.mapX, 0.f, 1.f) * 255.f);
        const uint8_t my = uint8_t(clampf(s.mapY, 0.f, 1.f) * 255.f);

        float on[kMaxLength], off[kMaxLength];
        for (int v = 0; v < kNumTracks; ++v) {
            const TrackSettings& vs = s.track[v];
            const int role = std::max(0, std::min(kNumRoles - 1, vs.role));
            const float d = clampf(vs.density, 0.f, 1.f);
            float sy = clampf(vs.synco, 0.f, 1.f);
            if (red) sy += (0.5f - sy) * clampf((energy - 0.75f) * 4.f, 0.f, 1.f);

            const bool map = s.mode == kModeMap && (role <= kOpenHat || role == kClap);
            float thOn, thOff;
            if (map) {
                for (int k = 0; k < L; ++k) on[k] = mapLevel(role, k, mx, my);
                for (int k = 0; k < L; ++k) off[k] = 0.5f * (on[k] + on[(k + 1) % L]);
                rankScores(off, L, uint32_t(v) * 7u + 3u);
                thOn = 255.f * (1.f - d);                       // Grids: level > ~density
                thOff = 255.f * (1.f - d * sy);
            } else {
                growScores(s, v, role, L, false, on);
                growScores(s, v, role, L, true, off);
                const float n = d * float(L);
                thOn = 255.f * (1.f - n * (1.f - sy) / float(L));
                thOff = 255.f * (1.f - n * sy / float(L));
            }

            // Evolve: a stored walk away from the root, voices joining one after another
            const float onset = 0.4f * u01(hash(uint32_t(s.variation), uint32_t(v), 0xE70u));
            const float ev = clampf((s.evolve - onset) / (1.f - onset), 0.f, 1.f);
            const float chaos = clampf(s.chaos, 0.f, 1.f);

            for (int k = 0; k < L; ++k) {
                const float x = float(k) / float(L);
                float bonus = 0.f;
                if (role == kKick) bonus = energy * 140.f * (1.f - x);
                else if (role == kSnare || role == kClap) bonus = energy * 110.f * (1.f - 0.8f * x);
                else if (role == kTom) bonus = energy * 230.f * x * x + (fill ? 120.f * x : 0.f);

                for (int half = 0; half < 2; ++half) {
                    float sc = half ? off[k] : on[k];
                    const uint32_t salt = uint32_t(k * 2 + half);
                    if (ev > 0.f) sc += ev * 190.f * s11(hash(uint32_t(s.variation) + 0x1000u, uint32_t(v), salt));
                    if (chaos > 0.f) sc += chaos * 150.f * s11(hash(chaosSeed, loop, uint32_t(v), salt));
                    sc += half ? 0.7f * bonus : bonus;
                    // a margin: rank scores sit exactly on the thresholds (e.g. density 0 vs the
                    // best-ranked step), and -ffast-math rounding must not tip them over
                    bool hit = sc > (half ? thOff : thOn) + 0.5f;
                    if (!half && k == 0 && red && (role == kKick || role == kCrash)) hit = true;
                    if (!hit) continue;

                    // accents on strong hits on the steps; between-step hits are ghosts
                    const bool accented = !half && sc >= 192.f;
                    float vel = s.velocity;
                    if (!accented) vel *= 1.f - 0.55f * clampf(s.accent, 0.f, 1.f);
                    if (half) vel *= 1.f - 0.3f * clampf(s.accent, 0.f, 1.f);
                    // velocity shape over the track's own length, from the start of the song
                    const uint32_t abs = loop * uint32_t(L) + uint32_t(k);
                    vel *= 1.f - clampf(vs.velDepth, 0.f, 1.f) * (1.f - velShape(s, vs, v, abs));
                    if (vs.humanize > 0.f)
                        vel += clampf(vs.humanize, 0.f, 1.f) * 30.f * s11(hash(chaosSeed + 0x5EEDu, loop, uint32_t(v), salt));
                    // Build: a crescendo over the last quarter of the loop
                    if (s.rollBuild && x >= 0.75f) vel *= 0.55f + 0.45f * (x - 0.75f) / 0.25f + 0.45f / float(L);
                    Hit& h = out.hit[k * 2 + half][v];
                    h.vel = uint8_t(clampf(std::round(vel), 1.f, 127.f));
                    h.roll = 1;
                    // Rolls: on the steps only, new every loop (reproducible: Chaos seed + loop)
                    const bool place = s.rollPlace == kRollAnywhere || (s.rollPlace == kRollLoopEnd && x >= 0.75f) ||
                                       (s.rollPlace == kRollFills && fill);
                    if (!half && place && vs.roll > 0.f &&
                        u01(hash(chaosSeed + 0x7011u, loop, uint32_t(v), uint32_t(k))) < clampf(vs.roll, 0.f, 1.f)) {
                        static const uint8_t kHits[4] = {2, 3, 4, 6};
                        const int which = s.rollHits == kRollMixed
                                              ? int(u01(hash(chaosSeed + 0x7012u, loop, uint32_t(v), uint32_t(k))) * 4.f)
                                              : std::max(0, std::min(3, s.rollHits));
                        h.roll = kHits[std::min(3, which)];
                        h.rollStart = uint8_t(clampf(std::round(vel * (1.f - clampf(s.rollRamp, 0.f, 1.f))), 1.f, 127.f));
                    }
                    h.note = role == kTom ? tomNote(s, vs.note, k, half, x, energy, fill) : vs.note;
                }
            }
        }
        if (s.choke) // an open hat replaces the closed hats on its step
            for (int j = 0; j < 2 * L; ++j) {
                bool open = false;
                for (int v = 0; v < kNumTracks; ++v)
                    open = open || (s.track[v].role == kOpenHat && out.hit[j][v].vel);
                if (open)
                    for (int v = 0; v < kNumTracks; ++v)
                        if (s.track[v].role == kClosedHat) out.hit[j][v].vel = 0;
            }
    }

    // the shape's level (0..1) at song step abs
    static float velShape(const Settings& s, const TrackSettings& vs, int v, uint32_t abs)
    {
        const int n = std::max(1, std::min(kMaxLength, vs.velLength));
        const int q = int(abs % uint32_t(n));
        switch (vs.velShape) {
        default:
        case kVelFlat: return 1.f;
        case kVelDownbeats: return q % 4 == 0 ? 1.f : (q % 2 == 0 ? 0.6f : 0.3f);
        case kVelOffbeats: return q % 4 == 2 ? 1.f : (q % 2 == 0 ? 0.5f : 0.3f);
        case kVelRampUp: return float(q + 1) / float(n);
        case kVelRampDown: return 1.f - float(q) / float(n);
        case kVelTriangle: return n < 2 ? 1.f : 1.f - std::fabs(2.f * float(q) / float(n - 1) - 1.f);
        case kVelEvery3: return q % 3 == 0 ? 1.f : 0.4f;
        case kVelRandom: return u01(hash(uint32_t(s.variation), uint32_t(v), uint32_t(q), 0xCFu));
        }
    }

private:
    static float mapLevel(int role, int k, uint8_t x, uint8_t y)
    {
        const int step = (k % 16) * 2;                         // the map is one bar of 16ths
        if (role == kOpenHat) {                                // the hat part, off-beat 8ths first
            const float l = grids::level(step, 2, x, y);
            return (k % 4 == 2) ? l : l * 0.35f;
        }
        if (role == kClap) {                                   // the snare part, backbeats first
            const float l = grids::level(step, 1, x, y);
            return (k % 8 == 4) ? l : l * 0.5f;
        }
        return grids::level(step, role == kClosedHat ? 2 : role, x, y);
    }

    // Metric weight of position p (0..L-1) for a base pattern: higher enters first
    static float metric(int basePattern, int p, int L)
    {
        auto tz = [](int n) { return n == 0 ? 6 : __builtin_ctz(unsigned(n)); };
        switch (basePattern) {
        default:
        case 0: return float(tz(p));                           // straight: 1, 3, 2-4, ...
        case 1: return p == 0 ? 6.f : float(tz(L - p));       // mirrored: late beats first
        case 2: return float(tz((p + L / 2) % L));             // half-bar turned
        case 3: return float(tz((p + 1) % L));                 // anticipations
        case 4: {                                              // 3-3-2 / clave
            const int q = p % 16;
            const bool clave = q == 0 || q == 3 || q == 6 || q == 10 || q == 12;
            return 0.5f * float(tz(p)) + (clave ? 3.f : 0.f);
        }
        }
    }

    // Rank-normalise: the best of n gets 255, the worst 255/n; ties broken by salt
    static void rankScores(float* sc, int n, uint32_t salt)
    {
        int idx[kMaxLength];
        float key[kMaxLength];
        for (int i = 0; i < n; ++i) {
            idx[i] = i;
            key[i] = sc[i] + 1e-3f * u01(hash(salt, uint32_t(i), 0x71Eu));
        }
        std::sort(idx, idx + n, [&](int a, int b) { return key[a] > key[b]; });
        for (int r = 0; r < n; ++r) sc[idx[r]] = 255.f * float(n - r) / float(n);
    }

    // Grow: the order in which voice v's hits enter, as rank scores
    static void growScores(const Settings& s, int v, int role, int L, bool between, float* sc)
    {
        // where each role's hits enter first: snare and clap backbeat, open hat off-beat, tom and perc syncopated
        static const int kRot16[kNumRoles] = {0, 4, 0, 2, 3, 0, 4, 3};
        const int rot = (kRot16[role] * L + 8) / 16;
        const int bp = std::max(0, std::min(kNumBasePatterns - 1, s.basePattern));
        const float b = s.branch == 0 ? 0.f : 0.3f;            // branch 0: the textbook order
        for (int k = 0; k < L; ++k) {
            // between steps: favour the ones just before a strong step
            const int p = ((between ? k + 1 : k) + rot) % L;
            float m = metric(bp, p, L) / 6.f;
            if (role == kClosedHat && !between) m = 0.5f + 0.5f * m * (k % 2 == 0 ? 1.f : 0.6f);
            const float n = u01(hash(uint32_t(s.branch), uint32_t(v), uint32_t(k), between ? 0xB7u : 0xA1u));
            sc[k] = (1.f - b) * m + b * n;
        }
        rankScores(sc, L, uint32_t(s.branch) * 31u + uint32_t(v) * 2u + (between ? 1u : 0u));
    }

    static uint8_t tomNote(const Settings& s, uint8_t base, int k, int half, float x, float energy, bool fill)
    {
        static const int kScale[kMaxTomPitches] = {0, 3, 5, 7, 10}; // minor pentatonic
        static const int kKit[kMaxTomPitches] = {41, 43, 45, 47, 48}; // GM toms, low..high
        const int np = std::max(1, std::min(kMaxTomPitches, s.tomPitches));
        int i = int(u01(hash(uint32_t(s.branch), uint32_t(s.variation), uint32_t(k * 2 + half), 0x707u)) * float(np));
        i -= int(std::round((energy + (fill ? 0.5f : 0.f)) * x * float(np))); // falls towards the end
        i = std::max(0, std::min(np - 1, i));
        if (s.tomMode == kTomKit) return uint8_t(kKit[i]);
        return uint8_t(std::min(127, base + kScale[i]));
    }
};

// The velocity of hit i (0..roll-1) of a hit / roll: climbing from rollStart to vel
inline uint8_t rollVelocity(const Hit& h, int i)
{
    if (h.roll <= 1) return h.vel;
    const float f = float(i) / float(h.roll - 1);
    return uint8_t(clampf(std::round(float(h.rollStart) + (float(h.vel) - float(h.rollStart)) * f), 1.f, 127.f));
}

// When step k's two slots play, in steps: on the step (every second step later by
// Swing) and halfway to the next step. Shared by the live Sequencer and render().
inline void slotTimes(int64_t k, float swing, double t[2])
{
    const double sw = 2.0 * double(clampf(swing, 0.5f, 0.9f)) - 1.0;
    const double on = double(k) + ((k & 1) ? sw : 0.0);
    const double next = double(k + 1) + (((k + 1) & 1) ? sw : 0.0);
    t[0] = on;
    t[1] = 0.5 * (on + next);
}

// ---- render: the notes of `steps` steps from the start, as the Sequencer plays them
// (a clock that starts at 0 with the same Chaos seed). emit(track, posSteps, note, vel, hitsInStep)
template <class Emit>
inline void render(const Settings& s, int64_t steps, uint32_t chaosSeed, Emit emit)
{
    const int L = std::max(2, std::min(kMaxLength, s.length));
    Pattern pat;
    uint32_t have = UINT32_MAX;
    for (int64_t k = 0; k < steps; ++k) {
        const uint32_t loop = uint32_t(k / L);
        if (loop != have) {
            PatternGenerator::compute(s, loop, chaosSeed, pat);
            have = loop;
        }
        double t[2], next[2];
        slotTimes(k, s.swing, t);
        slotTimes(k + 1, s.swing, next);
        for (int half = 0; half < 2; ++half) {
            for (int v = 0; v < kNumTracks; ++v) {
                const Hit& h = pat.hit[int(k % L) * 2 + half][v];
                if (!h.vel) continue;
                for (int i = 0; i < h.roll; ++i) {  // a roll spreads over the step
                    const double at = t[half] + (next[0] - t[0]) * double(i) / double(h.roll);
                    if (at < double(steps)) emit(v, at, h.note, rollVelocity(h, i), int(h.roll));
                }
            }
        }
    }
}

// ---- Sequencer: positions in steps -> timed MIDI events
struct MidiOut {
    uint32_t frame;
    uint8_t data[3];
};

class Sequencer {
public:
    static constexpr int kMaxEvents = 512;

    Settings settings;

    void setChaosSeed(uint32_t seed) { fChaosSeed = seed; }
    void invalidate() { fPatternLoop = UINT32_MAX; }
    const Pattern& pattern(uint32_t loop)
    {
        if (loop != fPatternLoop) {
            PatternGenerator::compute(settings, loop, fChaosSeed, fPattern);
            fPatternLoop = loop;
        }
        return fPattern;
    }

    // Start a block of `frames` at sample time `now`: note-offs due in it go out first
    void beginBlock(uint64_t now, uint32_t frames)
    {
        fCount = 0;
        fNow = now;
        fFrames = frames;
        for (int i = 0; i < fNumOffs;) {
            if (fOffs[i].at < now + frames) {
                push(uint32_t(fOffs[i].at > now ? fOffs[i].at - now : 0), 0x80 | fOffs[i].ch, fOffs[i].note, 0);
                fOffs[i] = fOffs[--fNumOffs];
            } else {
                ++i;
            }
        }
    }

    // The play head moved from step position p0 to p1 between frames f0 and f1 of
    // this block; stepFrames: the length of a step (for the gate)
    void advance(double p0, double p1, uint32_t f0, uint32_t f1, double stepFrames)
    {
        if (!(p1 > p0)) return;
        const int L = std::max(2, std::min(kMaxLength, settings.length));
        const int64_t k0 = int64_t(std::floor(p0)) - 1, k1 = int64_t(std::floor(p1)) + 1;
        for (int64_t k = std::max<int64_t>(0, k0 - 1); k <= k1; ++k) {
            double t[2], next[2];
            slotTimes(k, settings.swing, t);
            slotTimes(k + 1, settings.swing, next);
            if (t[0] >= p1 || next[0] + 0.5 < p0) continue;
            const uint32_t loop = uint32_t(k / L);
            const int pos = int(k % L);
            const Pattern& pat = pattern(loop);
            for (int half = 0; half < 2; ++half) {
                for (int v = 0; v < kNumTracks; ++v) {
                    const Hit& h = pat.hit[pos * 2 + half][v];
                    if (!h.vel) continue;
                    for (int i = 0; i < h.roll; ++i) {   // a roll spreads over the step
                        const double at = t[half] + (next[0] - t[0]) * double(i) / double(h.roll);
                        if (at < p0 || at >= p1) continue;
                        const uint32_t frame = f0 + uint32_t((at - p0) / (p1 - p0) * double(f1 - f0));
                        noteOn(frame, settings.track[v].channel & 15, h.note, rollVelocity(h, i),
                               stepFrames / double(h.roll));
                    }
                }
            }
        }
    }

    // Stop / relocate: every sounding note off at `frame`
    void allNotesOff(uint32_t frame)
    {
        for (int i = 0; i < fNumOffs; ++i) push(frame, 0x80 | fOffs[i].ch, fOffs[i].note, 0);
        fNumOffs = 0;
    }

    void pushThrough(uint32_t frame, const uint8_t* data) { push(frame, data[0], data[1], data[2]); }

    int count() const { return fCount; }
    const MidiOut& event(int i) const { return fEvents[i]; }
    // events in frame order (stable: a note-off before the note-on at the same frame)
    void sortEvents()
    {
        std::stable_sort(fEvents, fEvents + fCount,
                         [](const MidiOut& a, const MidiOut& b) { return a.frame < b.frame; });
    }

private:
    struct Off {
        uint64_t at;
        uint8_t ch, note;
    };
    static double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }

    void noteOn(uint32_t frame, uint8_t ch, uint8_t note, uint8_t vel, double stepFrames)
    {
        for (int i = 0; i < fNumOffs; ++i) {                     // retrigger: end the last one first
            if (fOffs[i].ch == ch && fOffs[i].note == note) {
                push(frame, 0x80 | ch, note, 0);
                fOffs[i] = fOffs[--fNumOffs];
                break;
            }
        }
        push(frame, 0x90 | ch, note, vel);
        const double gate = std::max(16.0, clampd(settings.gate, 0.02, 1.0) * stepFrames);
        const uint64_t at = fNow + frame + uint64_t(gate);
        if (at < fNow + fFrames) {
            push(uint32_t(at - fNow), 0x80 | ch, note, 0);
        } else if (fNumOffs < kMaxOffs) {
            fOffs[fNumOffs++] = {at, ch, note};
        } else {
            push(frame, 0x80 | ch, note, 0);
        }
    }

    void push(uint32_t frame, uint8_t a, uint8_t b, uint8_t c)
    {
        if (fCount >= kMaxEvents) return;
        if (fFrames > 0 && frame >= fFrames) frame = fFrames - 1;
        fEvents[fCount++] = {frame, {a, b, c}};
    }

    static constexpr int kMaxOffs = 128;
    Pattern fPattern;
    uint32_t fPatternLoop = UINT32_MAX;
    uint32_t fChaosSeed = 1;
    MidiOut fEvents[kMaxEvents];
    int fCount = 0;
    Off fOffs[kMaxOffs];
    int fNumOffs = 0;
    uint64_t fNow = 0;
    uint32_t fFrames = 0;
};

} // namespace ritmo
