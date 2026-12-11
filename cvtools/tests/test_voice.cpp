// CV Voice: note priority, pitch, glide, gates (minimum gate, retrigger gap),
// trigger, velocity, bend, mod sources, sustain, socket release, tuning and
// VCO profiles (CvVcoProfiles.hpp).
#include "CvBus.hpp"
#include "CvVcoProfiles.hpp"
#include "CvVoiceEngine.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static CvBus reader, writer;
static const double sr = 48000.0;
static const uint32_t n = 128;

static void on(CvVoiceEngine &v, int note, int vel = 100, int ch = 0) { const uint8_t m[3] = {uint8_t(0x90 | ch), uint8_t(note), uint8_t(vel)}; v.midi(m, 3); }
static void off(CvVoiceEngine &v, int note, int ch = 0) { const uint8_t m[3] = {uint8_t(0x80 | ch), uint8_t(note), 0}; v.midi(m, 3); }
static void cc(CvVoiceEngine &v, int c, int val) { const uint8_t m[3] = {0xb0, uint8_t(c), uint8_t(val)}; v.midi(m, 3); }
static void block(CvVoiceEngine &v) { reader.tick(); v.process(writer, n, sr); }
static float pitch(const CvVoiceEngine &v) { return reader.read(v.s.pitchOut, -99.f); }
static bool gate(const CvVoiceEngine &v) { return reader.read(v.s.gateOut) >= 0.5f; }

static CvVoiceEngine fresh()
{
    CvVoiceEngine v;
    v.setSampleRate(sr);
    v.reset();
    return v;
}

int main()
{
    const std::string name = "/maquina-cv-voice-" + std::to_string(getpid());
    CHECK(reader.open(name.c_str()) && writer.open(name.c_str()) && writer.registerWriter("CV Voice 1"), "open");

    // Pitch: C3 (48) = 0 V, 1 V/oct, exact semitones.
    {
        CvVoiceEngine v = fresh();
        block(v);
        CHECK(!gate(v), "gate low at rest");
        CHECK(pitch(v) == 0.f, "0 V before the first note: %g", pitch(v));
        on(v, 60); block(v);
        CHECK(pitch(v) == 1.f && gate(v), "C4 = 1 V, gate on: %g", pitch(v));
        off(v, 60); on(v, 49); block(v);
        CHECK(std::fabs(pitch(v) - 1.f / 12.f) < 1e-6f, "C#3 = 1/12 V");
        float val; bool smooth;
        reader.readSlot(v.s.pitchOut, val, smooth);
        CHECK(!smooth, "note jump steps");
        block(v);
        reader.readSlot(v.s.pitchOut, val, smooth);
        CHECK(!smooth, "steady pitch steps too (a missed jump block never ramps)");
        off(v, 49); block(v); block(v);
        v.s.transposeOct = -1; v.s.semitone = 2; v.s.fineCents = 50.f;
        on(v, 48); block(v);
        CHECK(std::fabs(pitch(v) - (-12.f + 2.f + 0.5f) / 12.f) < 1e-6f, "transpose/semi/fine %g", pitch(v));
        off(v, 48); block(v);
    }

    // Note priority.
    {
        CvVoiceEngine v = fresh();
        v.s.priority = NotePriority::Low;
        on(v, 60); on(v, 55); on(v, 64); block(v);
        CHECK(v.currentNote() == 55, "low priority -> 55");
        off(v, 55); block(v);
        CHECK(v.currentNote() == 60 && gate(v), "release low -> 60, gate stays");
        v.reset(); v.s.priority = NotePriority::High;
        on(v, 60); on(v, 55); on(v, 64); block(v);
        CHECK(v.currentNote() == 64, "high -> 64");
        v.reset(); v.s.priority = NotePriority::Last;
        on(v, 60); on(v, 55); on(v, 64); off(v, 64); block(v);
        CHECK(v.currentNote() == 55, "last after release -> 55");
    }

    // Minimum gate: a note shorter than a block still makes one high block.
    {
        CvVoiceEngine v = fresh();
        block(v);
        on(v, 60); off(v, 60); block(v);
        CHECK(gate(v), "short note: gate high one block");
        block(v);
        CHECK(!gate(v), "then low");
    }

    // Retrigger: a repeated note (off+on in one block) gets a low block first.
    {
        CvVoiceEngine v = fresh();
        on(v, 60); block(v); block(v);
        off(v, 60); on(v, 62); block(v);
        CHECK(!gate(v), "gap block");
        block(v);
        CHECK(gate(v) && v.currentNote() == 62, "new gate");
        // Legato with retrigger on: gap; with retrigger off: no gap.
        on(v, 64); block(v);
        CHECK(!gate(v), "legato retrigger gap");
        block(v);
        CHECK(gate(v), "legato gate back");
        v.s.retrigger = false;
        on(v, 65); block(v);
        CHECK(gate(v), "retrigger off: gate stays high");
    }

    // Trigger: 5 ms pulse per note, gap between two.
    {
        CvVoiceEngine v = fresh();
        v.s.trigOut = kEsx8GtFirst;
        int high = 0;
        on(v, 60);
        for (int b = 0; b < 10; ++b) { block(v); high += reader.read(kEsx8GtFirst) >= 0.5f; }
        CHECK(high == 2, "5 ms trigger = 2 blocks of 128: %d", high); // 240 samples
        on(v, 61); block(v);
        CHECK(reader.read(kEsx8GtFirst) >= 0.5f, "second trigger");
        on(v, 62); block(v);
        CHECK(reader.read(kEsx8GtFirst) < 0.5f, "gap before third");
        block(v);
        CHECK(reader.read(kEsx8GtFirst) >= 0.5f, "third trigger");
    }

    // Linear glide: Always, 100 ms from 0 V to 1 V, any interval same time.
    {
        CvVoiceEngine v = fresh();
        v.s.glideMode = GlideMode::Always; v.s.glideMs = 100.f;
        on(v, 48); block(v); off(v, 48); block(v);
        on(v, 60);
        const int blocks = int(std::ceil(0.1 * sr / n)); // 38
        float prev = 0.f;
        bool rising = true;
        for (int b = 0; b < blocks - 1; ++b) {
            block(v);
            float val; bool smooth;
            reader.readSlot(v.s.pitchOut, val, smooth);
            rising = rising && val > prev && val < 1.f && smooth;
            prev = val;
        }
        CHECK(rising, "linear glide rises smoothly, not there early (%g)", prev);
        block(v);
        CHECK(pitch(v) == 1.f, "linear glide arrives at 100 ms: %g", pitch(v));
        const float mid = 0.5f;
        (void)mid;
        // Twice the interval takes the same time.
        on(v, 84); // +3 V, legato
        for (int b = 0; b < blocks - 1; ++b) block(v);
        CHECK(pitch(v) < 3.f, "not there before");
        block(v);
        CHECK(pitch(v) == 3.f, "arrives at 100 ms: %g", pitch(v));
    }

    // Legato glide: only while a note is held.
    {
        CvVoiceEngine v = fresh();
        v.s.glideMode = GlideMode::Legato; v.s.glideMs = 50.f;
        on(v, 48); block(v); off(v, 48); block(v);
        on(v, 60); block(v);
        CHECK(pitch(v) == 1.f, "detached note jumps");
        on(v, 72); block(v);
        CHECK(pitch(v) > 1.f && pitch(v) < 2.f, "legato note glides: %g", pitch(v));
    }

    // Exponential glide: about 95 % after the glide time.
    {
        CvVoiceEngine v = fresh();
        v.s.glideMode = GlideMode::Always; v.s.glideShape = GlideShape::Exponential; v.s.glideMs = 100.f;
        on(v, 48); block(v); off(v, 48); block(v);
        on(v, 60);
        const int blocks = int(0.1 * sr / n);
        for (int b = 0; b < blocks; ++b) block(v);
        const float expect = 1.f - float(std::exp(-double(blocks * n) / (0.1 * sr / 3.0)));
        CHECK(std::fabs(pitch(v) - expect) < 1e-3f, "exp glide %g expect %g", pitch(v), expect);
        for (int b = 0; b < 200; ++b) block(v);
        CHECK(pitch(v) == 1.f, "exp glide settles exactly");
    }

    // Bend, velocity, mod sources, channel filter, sustain.
    {
        CvVoiceEngine v = fresh();
        v.s.velOut = kEs3First; v.s.modOut[0] = kEs3First + 1; v.s.modOut[1] = kEs3First + 2;
        v.s.modSource[1] = ModSource::Cc; v.s.modCc[1] = 74; v.s.modRange[1] = MacroRange::Bi5;
        on(v, 60, 127); cc(v, 1, 127); cc(v, 74, 0);
        const uint8_t bend[3] = {0xe0, 0x7f, 0x7f}; v.midi(bend, 3);
        block(v);
        CHECK(std::fabs(pitch(v) - (12.f + 2.f * 8191.f / 8192.f) / 12.f) < 1e-5f, "bend +2: %g", pitch(v));
        CHECK(reader.read(kEs3First) == 5.f, "velocity 127 = 5 V");
        CHECK(reader.read(kEs3First + 1) == 5.f, "mod wheel = 5 V");
        CHECK(reader.read(kEs3First + 2) == -5.f, "cc 74 at 0, bipolar = -5 V");
        v.s.channel = 2;
        on(v, 72, 100, 0); block(v);
        CHECK(v.currentNote() == 60, "other channel ignored");
        on(v, 72, 100, 1); block(v);
        CHECK(v.currentNote() == 72, "channel 2 accepted");
        v.s.channel = 0;
        off(v, 60); off(v, 72, 1);
        cc(v, 64, 127); on(v, 50); off(v, 50); block(v); block(v);
        CHECK(gate(v), "sustain holds gate");
        cc(v, 64, 0); block(v);
        CHECK(!gate(v), "pedal up releases");
        on(v, 50); cc(v, 123, 0); block(v); block(v);
        CHECK(!gate(v), "all notes off");
    }

    // Envelopes: attack time, decay to sustain, release, velocity, legato.
    {
        CvVoiceEngine v = fresh();
        const int out = kEsx8CvFirst + 1;
        v.s.envOut[0] = out;
        v.s.envRange[0] = MacroRange::Uni10;
        v.s.env[0] = {100.f, 200.f, 0.5f, 400.f};
        block(v);
        CHECK(reader.read(out) == 0.f, "env idle = 0 V");
        on(v, 60, 127);
        const int aBlocks = int(std::ceil(0.1 * sr / n)); // 38 blocks for 100 ms
        for (int b = 0; b < aBlocks - 2; ++b) block(v);
        CHECK(reader.read(out) > 8.f && reader.read(out) < 10.f, "attack nearly up: %g", reader.read(out));
        block(v); block(v);
        CHECK(reader.read(out) == 10.f || reader.read(out) > 9.9f, "attack peak after 100 ms: %g", reader.read(out));
        for (int b = 0; b < int(0.2 * sr / n); ++b) block(v);
        CHECK(std::fabs(reader.read(out) - 5.f) < 0.15f, "decay 98 %% to sustain after 200 ms: %g", reader.read(out));
        for (int b = 0; b < 200; ++b) block(v);
        CHECK(reader.read(out) == 5.f, "sustain 5 V: %g", reader.read(out));
        float val; bool smooth;
        reader.readSlot(out, val, smooth);
        CHECK(smooth, "env written smooth");
        off(v, 60);
        for (int b = 0; b < int(0.4 * sr / n) + 1; ++b) block(v);
        CHECK(reader.read(out) < 0.15f, "release 98 %% after 400 ms: %g", reader.read(out));
        for (int b = 0; b < 400; ++b) block(v);
        CHECK(reader.read(out) == 0.f, "back to 0 V");

        // Velocity 100 %: half velocity -> half the sustain level.
        v.s.envVel[0] = 1.f;
        on(v, 60, 64);
        for (int b = 0; b < 600; ++b) block(v);
        CHECK(std::fabs(reader.read(out) - 5.f * 64.f / 127.f) < 1e-3f, "velocity scales: %g", reader.read(out));
        off(v, 60);
        for (int b = 0; b < 600; ++b) block(v);

        // Retrigger off: a legato note keeps the envelope at sustain.
        v.s.envVel[0] = 0.f;
        v.s.retrigger = false;
        on(v, 60);
        for (int b = 0; b < 600; ++b) block(v);
        on(v, 62); block(v); block(v);
        CHECK(reader.read(out) == 5.f, "legato, retrigger off: stays at sustain %g", reader.read(out));
        // Retrigger on: gap block, then a new attack from the sustain level (no jump to 0).
        v.s.retrigger = true;
        on(v, 64); block(v);
        const float gapV = reader.read(out);
        CHECK(gapV < 5.f && gapV > 4.f, "gap block starts release, no jump: %g", gapV);
        block(v); block(v);
        CHECK(reader.read(out) > gapV, "new attack rises: %g", reader.read(out));
    }

    // Changing Output releases the old socket.
    {
        CvVoiceEngine v = fresh();
        on(v, 60); block(v);
        v.s.gateOut = kEsx8GtFirst + 4;
        block(v);
        CHECK(reader.read(kEs5GateFirst, -1.f) == -1.f, "old gate socket released");
        CHECK(reader.read(kEsx8GtFirst + 4) == 1.f, "new gate socket on");
        v.s.gateOut = kEsx8CvFirst + 7; // gate on a CV socket = cv_gate_volts
        block(v);
        CHECK(reader.read(kEsx8CvFirst + 7) == 5.f, "gate on CV socket = 5 V");
    }

    // Tuning: Manual (scale trim, offset), VCO profile (scale, tune to Root Note).
    {
        const PitchTuning m = manualTuning(12.f, -600.f); // 1 % wide, half an octave down
        CHECK(std::fabs(m.scale - 1.01f) < 1e-6f && std::fabs(m.offsetVolts + 0.5f) < 1e-6f, "manual %g %g", m.scale, m.offsetVolts);
        CHECK(std::fabs(noteHz(48.f) - 130.8128f) < 1e-3f && std::fabs(noteHz(69.f) - 440.f) < 1e-3f, "note Hz");

        VcoProfile p;
        CHECK(profileTuning(p, 48, true).scale == 1.f && profileTuning(p, 48, true).offsetVolts == 0.f, "empty slot = default");
        p.used = true;
        p.voltsPerOct = 0.95f;           // the chain needs 0.95 V for an octave
        p.hzAt0V = noteHz(48.f + 12.f);  // and plays C4 at 0 V
        const PitchTuning a = profileTuning(p, 48, true);
        CHECK(std::fabs(a.scale - 0.95f) < 1e-6f && std::fabs(a.offsetVolts + 0.95f) < 1e-5f, "tuned: one octave down %g %g", a.scale, a.offsetVolts);
        const PitchTuning b = profileTuning(p, 48, false);
        CHECK(b.scale == 0.95f && b.offsetVolts == 0.f, "untuned: scale only");
        CHECK(std::fabs(profileTuning(p, 60, true).offsetVolts) < 1e-5f, "root C4: already in tune");

        // The engine: C4 (1 octave up) -> 1 * scale + offset.
        CvVoiceEngine v = fresh();
        v.s.pitchScale = a.scale; v.s.pitchOffsetVolts = a.offsetVolts;
        on(v, 60); block(v);
        CHECK(std::fabs(pitch(v) - 0.f) < 1e-5f, "tuned C4 = 0 V (the VCO's C4): %g", pitch(v));
        CHECK(std::fabs(v.nominalSemis() - 12.f) < 1e-6f, "nominal = 12 semitones");
        off(v, 60); on(v, 72); block(v);
        CHECK(std::fabs(pitch(v) - 0.95f) < 1e-5f, "tuned C5 = 0.95 V: %g", pitch(v));
    }

    // VCO profile file: parse, format round trip, bad lines, path.
    {
        VcoProfiles pr; VcoNames nm; int errors = -1;
        parseVcoProfiles("# x\nvco 1 = 1.0123 131.2\nvco 1 name = Mother-32\nvco 1 socket = ES-3 1\n"
                         "vco 16 = 0.98 65.4 # low\nvco 17 = 1 100\nvco 2 = -1 100\nvco 3 socket = nowhere\nfoo = 1\n",
                         pr, &nm, &errors);
        CHECK(pr[0].used && std::fabs(pr[0].voltsPerOct - 1.0123f) < 1e-6f && std::fabs(pr[0].hzAt0V - 131.2f) < 1e-4f, "slot 1");
        CHECK(nm[0] == "Mother-32" && pr[0].socket == kEs3First, "slot 1 name, socket");
        CHECK(pr[15].used && !pr[1].used && !pr[2].used, "slot 16 used, bad slots unused");
        CHECK(errors == 4, "4 bad lines: %d", errors);
        VcoProfiles back; VcoNames backNames;
        parseVcoProfiles(formatVcoProfiles(pr, nm), back, &backNames, &errors);
        CHECK(errors == 0 && back[0].used && back[0].voltsPerOct == pr[0].voltsPerOct && back[0].hzAt0V == pr[0].hzAt0V
              && back[0].socket == pr[0].socket && backNames[0] == "Mother-32" && back[15].used, "round trip");
        CHECK(vcoProfilesPath("/zynthian/config/maquina-cv.conf") == "/zynthian/config/maquina-cv-vco.conf", "path next to settings");
        const std::string tmp = "/tmp/maquina-cv-vco-test-" + std::to_string(getpid()) + ".conf";
        CHECK(saveVcoProfiles(pr, nm, tmp), "save");
        VcoProfiles loaded;
        CHECK(loadVcoProfiles(loaded, nullptr, tmp) && loaded[0].used && loaded[15].used, "load");
        std::remove(tmp.c_str());
        CHECK(!loadVcoProfiles(loaded, nullptr, tmp) && !loaded[0].used, "missing file = all empty");
    }

    reader.close(); writer.close();
    shm_unlink(name.c_str());
    std::printf(failures ? "test_voice: %d failures\n" : "test_voice: OK\n", failures);
    return failures ? 1 : 0;
}
