// SPDX-License-Identifier: GPL-3.0-only
// ritmo_export - render Maquina Ritmo's groove to notes (JSON), for clips.
//
//   ritmo_export [symbol=value ...] [beats=N | bars=N] [beats_per_bar=4]
//
// symbol=value: the plugin's parameters by LV2 symbol (anything not given keeps its
// default). Without beats/bars: whole bars covering one loop, or a whole Auto fill
// cycle. Output, one object:
//   {"steps_per_beat": 4, "beats": 4, "loop_steps": 16,
//    "tracks": [{"track": 1, "role": "Kick", "channel": 10, "notes": [[beat, note, vel, length], ...]}, ...]}
// beat / length in beats from the clip start; channel 1-16. Built with the same engine
// and parameter table as the plugin, so the notes are the ones the plugin plays from bar 1.
#include "RitmoParams.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace ritmo;

int main(int argc, char** argv)
{
    const ParamTable& table = params();
    float v[kNumParams];
    for (int i = 0; i < kNumParams; ++i) v[i] = table.def[i].def;
    int beats = 0, bars = 0, bpb = 4;
    for (int a = 1; a < argc; ++a) {
        const std::string arg = argv[a];
        const size_t eq = arg.find('=');
        if (eq == std::string::npos) {
            std::fprintf(stderr, "ritmo_export: '%s' is not symbol=value\n", argv[a]);
            return 2;
        }
        const std::string key = arg.substr(0, eq);
        const float value = float(std::atof(arg.c_str() + eq + 1));
        if (key == "beats") beats = int(value);
        else if (key == "bars") bars = int(value);
        else if (key == "beats_per_bar") bpb = std::max(1, int(value));
        else {
            const int p = table.find(key.c_str());
            if (p < 0) {
                std::fprintf(stderr, "ritmo_export: unknown parameter '%s'\n", key.c_str());
                return 2;
            }
            v[p] = std::max(table.def[p].min, std::min(table.def[p].max, value));
        }
    }
    Settings s;
    applyParams(v, s);
    const int spb = kStepsPerBeat[std::max(0, std::min(5, int(v[pDivision] + 0.5f)))];
    const int L = std::max(2, std::min(kMaxLength, s.length));
    if (bars > 0) beats = bars * bpb;
    if (beats <= 0) {
        static const int kFillEvery[5] = {1, 2, 4, 8, 16};
        const int loops = kFillEvery[std::max(0, std::min(4, s.autoFill))];
        const double loopBeats = double(L * loops) / spb;
        beats = std::max(1, int(std::ceil(loopBeats / bpb - 1e-9))) * bpb;
    }
    beats = std::max(1, std::min(256, beats));

    std::vector<std::string> notes(kNumTracks);
    std::vector<int> count(kNumTracks, 0);
    const double len = std::max(0.02, double(s.gate)) / spb;
    render(s, int64_t(beats) * spb, chaosSeedOf(v), [&](int t, double pos, int note, int vel, int hits) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%s[%.6g, %d, %d, %.6g]", count[t] ? ", " : "", pos / spb, note, vel, len / hits);
        notes[t] += buf;
        ++count[t];
    });
    std::printf("{\"steps_per_beat\": %d, \"beats\": %d, \"loop_steps\": %d, \"tracks\": [", spb, beats, L);
    for (int t = 0; t < kNumTracks; ++t)
        std::printf("%s\n  {\"track\": %d, \"role\": \"%s\", \"channel\": %d, \"notes\": [%s]}", t ? "," : "", t + 1,
                    kRoleLabels[s.track[t].role], s.track[t].channel + 1, notes[t].c_str());
    std::printf("\n]}\n");
    return 0;
}
