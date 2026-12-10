// CV Clock: pulses per bar for every rate, any block size; swing; offset;
// shift; reset on start and on jumps; run gate; internal tempo and fallback.
#include "CvBus.hpp"
#include "CvClockEngine.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static CvBus reader, writer;
static const double sr = 48000.0;

// Runs the host transport from q = start for `quarters`, counts rising edges and
// the quarter position of each one on clock output 0.
struct Run {
    int edges = 0, resets = 0;
    double firstEdges[8] = {};
};

static Run runHost(CvClockEngine &e, double start, double quarters, uint32_t n, double bpm = 120.0, bool playing = true)
{
    Run r;
    const double perBlock = double(n) / sr * bpm / 60.0;
    bool last = false, lastRst = false;
    const long blocks = long(std::floor(quarters / perBlock + 1e-6));
    for (long b = 0; b < blocks; ++b) {
        const double q = start + double(b) * perBlock;
        ClockTransport t;
        t.playing = playing; t.bbtValid = true; t.quarters = q; t.bpm = bpm; t.barQuarters = 4.0;
        reader.tick();
        e.process(writer, n, sr, t);
        const bool g = reader.read(kEsx8GtFirst) >= 0.5f;
        const bool rs = reader.read(kEsx8GtFirst + 7) >= 0.5f;
        if (g && !last) { if (r.edges < 8) r.firstEdges[r.edges] = q; ++r.edges; }
        if (rs && !lastRst) ++r.resets;
        last = g; lastRst = rs;
    }
    return r;
}

static CvClockEngine fresh(ClockRate rate)
{
    CvClockEngine e;
    e.s.clk[0].socket = kEsx8GtFirst;
    e.s.clk[0].rate = rate;
    e.s.resetOut = kEsx8GtFirst + 7;
    e.s.runOut = kEsx8GtFirst + 6;
    e.reset();
    return e;
}

int main()
{
    const std::string name = "/maquina-cv-clock-" + std::to_string(getpid());
    CHECK(reader.open(name.c_str()) && writer.open(name.c_str()) && writer.registerWriter("CV Clock 1"), "open");

    // Pulses in 8 bars at 120 BPM for every rate and block size.
    const double per8Bars[kNumClockRates] = {2, 4, 8, 16, 32, 64, 128, 256, 48, 96, 192, 768, 1536};
    const uint32_t sizes[] = {1, 64, 128, 333};
    for (uint32_t n : sizes)
        for (int r = 0; r < kNumClockRates; ++r) {
            if (n > 128 && r == int(ClockRate::Ppqn48)) continue; // 500-sample steps need blocks <= 125 for 2 blocks per step
            if (n == 1 && r >= int(ClockRate::Ppqn24)) continue;  // slow; covered by 64
            CvClockEngine e = fresh(ClockRate(r));
            const Run run = runHost(e, 0.0, 32.0, n);
            CHECK(run.edges == int(per8Bars[r]), "rate %d block %u: %d pulses, want %g", r, n, run.edges, per8Bars[r]);
            CHECK(run.firstEdges[0] < double(n) / sr * 2.0 + 1e-9, "rate %d block %u: first pulse at start (%g)", r, n, run.firstEdges[0]);
            CHECK(run.resets == 1, "one reset at start (%d)", run.resets);
        }

    // Step positions: 1/16 at 128-frame blocks, edges within one block of k/4.
    {
        CvClockEngine e = fresh(ClockRate::Sixteenth);
        const Run run = runHost(e, 0.0, 4.0, 128);
        const double blockQ = 128.0 / sr * 2.0;
        bool ok = true;
        for (int k = 0; k < 8; ++k) ok = ok && std::fabs(run.firstEdges[k] - 0.25 * k) <= blockQ;
        CHECK(ok, "1/16 edges on the grid");
    }

    // Swing 66.7 %: odd 1/16 steps start 2/3 into each 1/8.
    {
        CvClockEngine e = fresh(ClockRate::Sixteenth);
        e.s.clk[0].swing = 66.6667f;
        const Run run = runHost(e, 0.0, 4.0, 64);
        const double blockQ = 64.0 / sr * 2.0;
        CHECK(run.edges == 16, "swing keeps the count (%d)", run.edges);
        CHECK(std::fabs(run.firstEdges[1] - 1.0 / 3.0) <= blockQ, "swung step at 1/3 q: %g", run.firstEdges[1]);
        CHECK(std::fabs(run.firstEdges[2] - 0.5) <= blockQ, "next pair on the beat: %g", run.firstEdges[2]);
    }

    // Shift 50 %: quarter pulses on the off-beats.
    {
        CvClockEngine e = fresh(ClockRate::Quarter);
        e.s.clk[0].shift = 50.f;
        const Run run = runHost(e, 0.0, 4.0, 128);
        const double blockQ = 128.0 / sr * 2.0;
        CHECK(run.edges == 4, "shifted count %d", run.edges);
        CHECK(std::fabs(run.firstEdges[0] - 0.5) <= blockQ && std::fabs(run.firstEdges[1] - 1.5) <= blockQ, "off-beats: %g %g", run.firstEdges[0], run.firstEdges[1]);
    }

    // Loop jump: from q = 7.9 back to 0 -> a reset pulse and a pulse on the downbeat.
    {
        CvClockEngine e = fresh(ClockRate::Quarter);
        Run a = runHost(e, 6.0, 1.99, 128);
        Run b = runHost(e, 0.0, 1.0, 128);
        CHECK(a.resets == 1, "reset at start");
        CHECK(b.resets == 1, "reset on loop jump (%d)", b.resets);
        CHECK(b.edges == 1 && b.firstEdges[0] < 0.01, "downbeat after jump: %d edges, first %g", b.edges, b.firstEdges[0]);
        e.s.resetOnJump = false;
        runHost(e, 6.0, 1.99, 128);
        Run c = runHost(e, 0.0, 1.0, 128);
        CHECK(c.resets == 0, "no reset with Reset on Jump off");
    }

    // Stopped: no clocks, run gate low; playing: run gate high.
    {
        CvClockEngine e = fresh(ClockRate::Sixteenth);
        Run r = runHost(e, 0.0, 4.0, 128, 120.0, false);
        CHECK(r.edges == 0 && reader.read(kEsx8GtFirst + 6) < 0.5f, "stopped: silent");
        runHost(e, 0.0, 0.1, 128);
        CHECK(reader.read(kEsx8GtFirst + 6) >= 0.5f, "run gate high while playing");
    }

    // Internal tempo, and the fallback when the host sends no BBT.
    {
        for (int mode = 0; mode < 2; ++mode) {
            CvClockEngine e = fresh(ClockRate::Quarter);
            e.s.bpm = 90.f;
            if (mode == 0) { e.s.source = ClockSource::Internal; e.s.run = true; }
            int edges = 0; bool last = false;
            const int blocks = int(60.0 * sr / 128); // one minute
            for (int b = 0; b < blocks; ++b) {
                ClockTransport t; t.playing = true; t.bbtValid = false;
                reader.tick();
                e.process(writer, 128, sr, t);
                const bool g = reader.read(kEsx8GtFirst) >= 0.5f;
                edges += g && !last; last = g;
            }
            CHECK(edges == 90, "%s: 90 BPM = 90 quarters a minute: %d", mode ? "fallback" : "internal", edges);
            CHECK(e.bpmUsed() == 90.f, "bpm readout");
        }
    }

    // Clock on a CV socket = cv_gate_volts.
    {
        CvClockEngine e = fresh(ClockRate::Quarter);
        e.s.clk[1].socket = kEs3First;
        e.s.clk[1].rate = ClockRate::Quarter;
        ClockTransport t; t.playing = true; t.bbtValid = true; t.bpm = 120; t.quarters = 0;
        reader.tick();
        e.process(writer, 128, sr, t);
        CHECK(reader.read(kEs3First) == 5.f, "clock on ES-3 = 5 V");
    }

    reader.close(); writer.close();
    shm_unlink(name.c_str());
    std::printf(failures ? "test_clock: %d failures\n" : "test_clock: OK\n", failures);
    return failures ? 1 : 0;
}
