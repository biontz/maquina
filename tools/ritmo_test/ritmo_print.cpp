// SPDX-License-Identifier: GPL-3.0-only
// ritmo_print - print Maquina Ritmo patterns as text (x accent, o hit, . ghost between steps)
//   ritmo_print [key=value ...]   keys: mode length energy evolve chaos branch variation base
//                                 x y fill density<t> synco<t> role<t> (t = 0..7) loops
#include "RitmoEngine.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace ritmo;
int main(int argc, char** argv)
{
    Settings s;
    int loops = 1;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        size_t eq = a.find('=');
        if (eq == std::string::npos) continue;
        std::string k = a.substr(0, eq);
        float v = std::atof(a.c_str() + eq + 1);
        if (k == "mode") s.mode = int(v);
        else if (k == "length") s.length = int(v);
        else if (k == "energy") s.energy = v;
        else if (k == "evolve") s.evolve = v;
        else if (k == "chaos") s.chaos = v;
        else if (k == "branch") s.branch = int(v);
        else if (k == "variation") s.variation = int(v);
        else if (k == "base") s.basePattern = int(v);
        else if (k == "x") s.mapX = v;
        else if (k == "y") s.mapY = v;
        else if (k == "fill") s.fill = v > 0.5f;
        else if (k == "autofill") s.autoFill = int(v);
        else if (k == "loops") loops = int(v);
        else if (k == "toms") s.tomPitches = int(v);
        else if (k.rfind("density", 0) == 0) s.track[std::atoi(k.c_str() + 7)].density = v;
        else if (k.rfind("synco", 0) == 0) s.track[std::atoi(k.c_str() + 5)].synco = v;
        else if (k.rfind("role", 0) == 0) s.track[std::atoi(k.c_str() + 4)].role = int(v);
    }
    static const char* names[kNumRoles] = {"BD", "SD", "CH", "OH", "TM", "CR", "CP", "PC"};
    Pattern p;
    for (int n = 0; n < loops; ++n) {
        PatternGenerator::compute(s, uint32_t(n), 1234u, p);
        std::printf("loop %d\n", n);
        for (int v = 0; v < kNumTracks; ++v) {
            std::printf("  %d %s ", v + 1, names[s.track[v].role]);
            for (int k = 0; k < p.length; ++k) {
                const Hit& on = p.hit[2 * k][v];
                const Hit& off = p.hit[2 * k + 1][v];
                std::putchar(on.vel ? (on.vel >= s.velocity ? 'X' : 'o') : (k % 4 == 0 ? '|' : '-'));
                std::putchar(off.vel ? '.' : ' ');
            }
            if (s.track[v].role == kTom) {
                std::printf("  notes:");
                for (int j = 0; j < 2 * p.length; ++j) if (p.hit[j][v].vel) std::printf(" %d", p.hit[j][v].note);
            }
            std::putchar('\n');
        }
    }
}
