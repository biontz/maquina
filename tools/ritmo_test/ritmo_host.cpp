// SPDX-License-Identifier: GPL-3.0-only
// ritmo_host - run the Maquina Ritmo LV2 plugin headless and print its MIDI output.
//   ritmo_host internal|midiclock|host SECONDS [symbol=value ...]
// internal: Clock=Internal, Run on, 120 BPM. midiclock: sends Start + 24 ppqn at 120 BPM.
// host: sends time:Position (playing, 120 BPM, 4/4) every block, starting at bar 1.
// AUTO=1: Clock=Auto instead. STOPAT=s (host): bar/beat freeze from s seconds on (= stopped). FROZEN=1 (host): bar/beat stand still while playing (Zynthian's JACK
// transport did that). NOSTART=1 (midiclock): ticks without Start.
// Prints "time_ms status note vel" per event; checks timing against the step grid.
#include <lilv/lilv.h>
#include <lv2/atom/atom.h>
#include <lv2/atom/forge.h>
#include <lv2/atom/util.h>
#include <lv2/midi/midi.h>
#include <lv2/options/options.h>
#include <lv2/buf-size/buf-size.h>
#include <lv2/time/time.h>
#include <lv2/urid/urid.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static std::map<std::string, LV2_URID> g_urids;
static LV2_URID map_uri(LV2_URID_Map_Handle, const char* uri)
{
    auto it = g_urids.find(uri);
    if (it != g_urids.end()) return it->second;
    LV2_URID id = LV2_URID(g_urids.size() + 1);
    g_urids[uri] = id;
    return id;
}

int main(int argc, char** argv)
{
    if (argc < 3) { std::fprintf(stderr, "usage: ritmo_host internal|midiclock|host SECONDS [sym=val...]\n"); return 2; }
    const std::string mode = argv[1];
    const double seconds = std::atof(argv[2]);
    const double sr = 48000.0;
    const uint32_t block = 256;

    LilvWorld* world = lilv_world_new();
    lilv_world_load_all(world);
    LilvNode* uri = lilv_new_uri(world, "urn:maquina:ritmo");
    const LilvPlugin* plug = lilv_plugins_get_by_uri(lilv_world_get_all_plugins(world), uri);
    if (!plug) { std::fprintf(stderr, "plugin not found (LV2_PATH?)\n"); return 1; }

    LV2_URID_Map map = {nullptr, map_uri};
    LV2_Feature mapF = {LV2_URID__map, &map};
    int32_t blk = block, seq = 8192;
    float srate = float(sr);
    LV2_Options_Option opts[] = {
        {LV2_OPTIONS_INSTANCE, 0, map_uri(nullptr, LV2_BUF_SIZE__maxBlockLength), sizeof(int32_t), map_uri(nullptr, LV2_ATOM__Int), &blk},
        {LV2_OPTIONS_INSTANCE, 0, map_uri(nullptr, LV2_BUF_SIZE__minBlockLength), sizeof(int32_t), map_uri(nullptr, LV2_ATOM__Int), &blk},
        {LV2_OPTIONS_INSTANCE, 0, map_uri(nullptr, LV2_BUF_SIZE__sequenceSize), sizeof(int32_t), map_uri(nullptr, LV2_ATOM__Int), &seq},
        {LV2_OPTIONS_INSTANCE, 0, map_uri(nullptr, "http://lv2plug.in/ns/ext/parameters#sampleRate"), sizeof(float), map_uri(nullptr, LV2_ATOM__Float), &srate},
        {LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr}};
    LV2_Feature optF = {LV2_OPTIONS__options, opts};
    const LV2_Feature* feats[] = {&mapF, &optF, nullptr};
    LilvInstance* inst = lilv_plugin_instantiate(plug, sr, feats);
    if (!inst) { std::fprintf(stderr, "instantiate failed\n"); return 1; }

    // controls: defaults, then the command line
    const uint32_t nports = lilv_plugin_get_num_ports(plug);
    std::vector<float> ctl(nports, 0.f), mins(nports), maxs(nports), defs(nports);
    lilv_plugin_get_port_ranges_float(plug, mins.data(), maxs.data(), defs.data());
    std::map<std::string, uint32_t> sym;
    for (uint32_t i = 0; i < nports; ++i) {
        const LilvPort* p = lilv_plugin_get_port_by_index(plug, i);
        sym[lilv_node_as_string(lilv_port_get_symbol(plug, p))] = i;
        ctl[i] = defs[i];
    }
    if (mode == "internal") { ctl[sym["clock_source"]] = 3; ctl[sym["run"]] = 1; }
    if (mode == "midiclock") ctl[sym["clock_source"]] = std::getenv("AUTO") ? 0 : 2;
    if (mode == "host") ctl[sym["clock_source"]] = std::getenv("AUTO") ? 0 : 1;
    bool rolls = false; // roll hits sit between the half-steps: no grid check
    for (int a = 3; a < argc; ++a) {
        std::string s = argv[a];
        if (s.find("_roll=") != std::string::npos && std::atof(s.c_str() + s.find('=') + 1) > 0) rolls = true;
        size_t eq = s.find('=');
        if (!sym.count(s.substr(0, eq))) { std::fprintf(stderr, "no port %s\n", s.c_str()); return 1; }
        ctl[sym[s.substr(0, eq)]] = float(std::atof(s.c_str() + eq + 1));
    }
    alignas(8) static uint8_t inbuf[16384], outbuf[16384];
    for (uint32_t i = 0; i < nports; ++i) {
        if (i == 0) lilv_instance_connect_port(inst, i, inbuf);
        else if (i == 1) lilv_instance_connect_port(inst, i, outbuf);
        else lilv_instance_connect_port(inst, i, &ctl[i]);
    }
    lilv_instance_activate(inst);

    LV2_Atom_Forge forge;
    lv2_atom_forge_init(&forge, &map);
    const LV2_URID midiEv = map_uri(nullptr, LV2_MIDI__MidiEvent), seqT = map_uri(nullptr, LV2_ATOM__Sequence);
    const LV2_URID chunk = map_uri(nullptr, LV2_ATOM__Chunk);
    const double bpm = 120.0, tickFrames = sr * 60.0 / bpm / 24.0;
    double nextTick = 0.0;
    uint64_t ticks = 0;
    const uint64_t total = uint64_t(seconds * sr);
    int notes = 0, offgrid = 0;
    const double div = ctl[sym["division"]];
    const double spbTab[] = {1, 2, 3, 4, 6, 8};
    const double stepFrames = sr * 60.0 / bpm / spbTab[int(div)];
    for (uint64_t t = 0; t < total; t += block) {
        lv2_atom_forge_set_buffer(&forge, inbuf, sizeof inbuf);
        LV2_Atom_Forge_Frame f;
        lv2_atom_forge_sequence_head(&forge, &f, 0);
        if (mode == "host") {
            const double stopAt = std::getenv("STOPAT") ? std::atof(std::getenv("STOPAT")) : 1e9;
            const double beat = std::getenv("FROZEN") ? 2.0 : std::min(double(t) / sr, stopAt) * bpm / 60.0;
            LV2_Atom_Forge_Frame o;
            lv2_atom_forge_frame_time(&forge, 0);
            lv2_atom_forge_object(&forge, &o, 0, map_uri(nullptr, LV2_TIME__Position));
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__frame)); lv2_atom_forge_long(&forge, int64_t(t));
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__speed)); lv2_atom_forge_float(&forge, 1.f);
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__bar)); lv2_atom_forge_long(&forge, int64_t(beat / 4.0));
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__barBeat)); lv2_atom_forge_float(&forge, float(beat - 4.0 * int64_t(beat / 4.0)));
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__beatUnit)); lv2_atom_forge_int(&forge, 4);
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__beatsPerBar)); lv2_atom_forge_float(&forge, 4.f);
            lv2_atom_forge_key(&forge, map_uri(nullptr, LV2_TIME__beatsPerMinute)); lv2_atom_forge_float(&forge, float(bpm));
            lv2_atom_forge_pop(&forge, &o);
        }
        if (mode == "midiclock") {
            if (t == 0 && !std::getenv("NOSTART")) { uint8_t m = 0xFA; lv2_atom_forge_frame_time(&forge, 0); lv2_atom_forge_atom(&forge, 1, midiEv); lv2_atom_forge_write(&forge, &m, 1); }
            while (nextTick < double(t + block)) {
                uint8_t m = 0xF8;
                lv2_atom_forge_frame_time(&forge, int64_t(nextTick) - int64_t(t));
                lv2_atom_forge_atom(&forge, 1, midiEv); lv2_atom_forge_write(&forge, &m, 1);
                nextTick += tickFrames; ++ticks;
            }
        }
        lv2_atom_forge_pop(&forge, &f);
        LV2_Atom_Sequence* out = reinterpret_cast<LV2_Atom_Sequence*>(outbuf);
        out->atom.type = chunk;
        out->atom.size = sizeof(outbuf) - sizeof(LV2_Atom);
        lilv_instance_run(inst, block);
        if (out->atom.type != seqT) continue;
        LV2_ATOM_SEQUENCE_FOREACH(out, ev) {
            if (ev->body.type != midiEv) continue;
            const uint8_t* m = reinterpret_cast<const uint8_t*>(ev + 1);
            const double at = double(t + uint64_t(ev->time.frames));
            if ((m[0] & 0xF0) == 0x90) {
                ++notes;
                const double steps = at / stepFrames, frac = steps * 2.0 - std::llround(steps * 2.0);
                const bool ok = mode == "midiclock" ? std::fabs(frac) * stepFrames / 2.0 <= tickFrames : std::fabs(frac) * stepFrames / 2.0 < 2.0;
                if (!ok && ctl[sym["swing"]] <= 50.f && !rolls) ++offgrid;
            }
            std::printf("%8.1f ms  %02X %3d %3d\n", at / sr * 1000.0, m[0], ev->body.size > 1 ? m[1] : 0, ev->body.size > 2 ? m[2] : 0);
        }
    }
    std::fprintf(stderr, "%s: %d notes, %d off the half-step grid\n", mode.c_str(), notes, offgrid);
    lilv_instance_deactivate(inst);
    lilv_instance_free(inst);
    lilv_node_free(uri);
    lilv_world_free(world);
    return offgrid ? 1 : 0;
}
