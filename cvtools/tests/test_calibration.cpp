// CV Voice auto-calibration: pitch detection (sine, saw, square, narrow pulse),
// the fit, and whole runs against a simulated VCO (scale error, offset, audio
// round-trip latency, noise), plus no signal, noise only and cancel.
#include "CvCalibration.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static float cents(float a, float b) { return 1200.f * std::log2(a / b); }

enum Wave { Sine, Saw, Square, Pulse10 };

static float wave(Wave w, double ph)
{
    ph -= std::floor(ph);
    switch (w) {
    case Sine: return float(std::sin(6.283185307179586 * ph));
    case Saw: return float(2.0 * ph - 1.0);
    case Square: return ph < 0.5 ? 1.f : -1.f;
    default: return ph < 0.1 ? 1.f : -0.1f;
    }
}

// A VCO: Hz = hz0 * 2^(volts / vpo), heard through `latency` samples of delay.
struct SimVco {
    double rate = 48000.0, vpo = 1.0, hz0 = 130.8128, phase = 0.0, amp = 0.5, noise = 0.0;
    Wave w = Saw;
    std::vector<float> line;
    size_t pos = 0;
    unsigned seed = 1;
    float next(float volts)
    {
        phase += hz0 * std::exp2(double(volts) / vpo) / rate;
        float s = float(amp) * wave(w, phase);
        if (noise > 0.0) { seed = seed * 1664525u + 1013904223u; s += float(noise * (double(seed >> 8) / 8388608.0 - 1.0)); }
        if (line.empty()) return s;
        const float out = line[pos];
        line[pos] = s;
        pos = (pos + 1) % line.size();
        return out;
    }
};

// Run a whole calibration block by block; the "background thread" analyses inline.
static CalibrationRun::Output runAll(CalibrationRun &cal, const std::function<float(float)> &vco, double rate,
                                     uint32_t block, int *blocks = nullptr, bool *gateAlwaysOn = nullptr)
{
    std::vector<float> in(block);
    float lastVolts = 0.f;
    CalibrationRun::Output o;
    int n = 0;
    bool gateOn = true;
    cal.start(48, true);
    for (; n < 100000 && cal.running(); ++n) {
        for (uint32_t i = 0; i < block; ++i) in[i] = vco(lastVolts);
        o = cal.process(in.data(), block);
        if (o.active && cal.state() == CalState::Running) { lastVolts = o.volts; gateOn = gateOn && o.gate; }
        if (cal.analysisPending()) cal.analyze();
    }
    if (blocks) *blocks = n;
    if (gateAlwaysOn) *gateAlwaysOn = gateOn;
    (void)rate;
    return o;
}

int main()
{
    // Pitch detection: 4 waves x 30 Hz .. 2 kHz, within 1 cent.
    {
        const double rate = 48000.0;
        std::vector<float> x(size_t(rate * kCalMeasureSec));
        const Wave waves[] = {Sine, Saw, Square, Pulse10};
        const char *names[] = {"sine", "saw", "square", "pulse 10 %"};
        const float freqs[] = {30.f, 65.4f, 130.8f, 261.6f, 440.f, 987.8f, 2093.f};
        float worst = 0.f;
        for (int w = 0; w < 4; ++w)
            for (float f : freqs) {
                for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * wave(waves[w], double(f) * double(i) / rate + 0.13);
                const float hz = detectPitch(x.data(), x.size(), rate);
                const float c = hz > 0.f ? std::fabs(cents(hz, f)) : 9999.f;
                worst = std::fmax(worst, c);
                CHECK(c < 1.f, "%s %.1f Hz: detected %.3f Hz (%.2f cents)", names[w], double(f), double(hz), double(c));
            }
        std::printf("pitch detection: worst error %.3f cents\n", double(worst));
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.f;
        CHECK(detectPitch(x.data(), x.size(), rate) == 0.f, "silence: no pitch");
        unsigned seed = 7;
        for (size_t i = 0; i < x.size(); ++i) { seed = seed * 1664525u + 1013904223u; x[i] = float(double(seed >> 8) / 8388608.0 - 1.0) * 0.3f; }
        CHECK(detectPitch(x.data(), x.size(), rate) == 0.f, "white noise: no pitch");
    }

    // The fit: exact points give the line back; one bad point -> Unstable; slope 0 / wrong way -> out of range.
    {
        float hz[kCalSteps];
        for (int i = 0; i < kCalSteps; ++i) hz[i] = 200.f * std::exp2(kCalVolts[i] / 1.04f);
        CalFit f = fitCalibration(kCalVolts, hz, kCalSteps);
        CHECK(f.state == CalState::Done && std::fabs(f.voltsPerOct - 1.04f) < 1e-4f && std::fabs(f.hzAt0V - 200.f) < 0.01f,
              "fit %d %g %g", int(f.state), double(f.voltsPerOct), double(f.hzAt0V));
        hz[2] = 0.f; hz[4] = 0.f;
        CHECK(fitCalibration(kCalVolts, hz, kCalSteps).state == CalState::Done, "3 good points are enough");
        hz[3] = 0.f;
        CHECK(fitCalibration(kCalVolts, hz, kCalSteps).state == CalState::NoSignal, "2 points: no result");
        for (int i = 0; i < kCalSteps; ++i) hz[i] = 200.f * std::exp2(kCalVolts[i]);
        hz[2] *= std::exp2(40.f / 1200.f); // one step 40 cents off (VCO not settled)
        CHECK(fitCalibration(kCalVolts, hz, kCalSteps).state == CalState::Unstable, "40 cents off: unstable");
        for (int i = 0; i < kCalSteps; ++i) hz[i] = 200.f * std::exp2(-kCalVolts[i]);
        CHECK(fitCalibration(kCalVolts, hz, kCalSteps).state == CalState::OutOfRange, "falling pitch: out of range");
        for (int i = 0; i < kCalSteps; ++i) hz[i] = 200.f * std::exp2(kCalVolts[i] / 3.f);
        CHECK(fitCalibration(kCalVolts, hz, kCalSteps).state == CalState::OutOfRange, "3 V/oct: out of range");
    }

    // Whole runs: the profile matches the simulated VCO within 1 cent over the range.
    {
        struct Case { double rate; uint32_t block; double vpo, hz0, latencyMs, noise; Wave w; const char *name; };
        const Case cases[] = {
            {48000, 128, 1.0, 130.8128, 0, 0, Saw, "ideal"},
            {48000, 256, 0.947, 196.0, 25, 0.01, Saw, "ES-3 scale error, 25 ms latency, noise"},
            {44100, 64, 1.06, 98.0, 40, 0.02, Square, "44.1 kHz, square, 40 ms"},
            {96000, 512, 1.012, 261.6, 15, 0, Pulse10, "96 kHz, narrow pulse"},
        };
        for (const Case &c : cases) {
            SimVco vco;
            vco.rate = c.rate; vco.vpo = c.vpo; vco.hz0 = c.hz0; vco.noise = c.noise; vco.w = c.w;
            vco.line.assign(size_t(c.rate * c.latencyMs / 1000.0) + 1, 0.f);
            CalibrationRun cal;
            cal.prepare(c.rate);
            int blocks = 0;
            bool gateOn = false;
            runAll(cal, [&](float v) { return vco.next(v); }, c.rate, c.block, &blocks, &gateOn);
            const CalFit &f = cal.fit();
            CHECK(f.state == CalState::Done, "%s: state %d", c.name, int(f.state));
            float worst = 0.f;
            for (float v = -1.f; v <= 3.f; v += 0.25f) {
                const float real = float(c.hz0 * std::exp2(double(v) / c.vpo)), fitted = f.hzAt0V * std::exp2(v / f.voltsPerOct);
                worst = std::fmax(worst, std::fabs(cents(fitted, real)));
            }
            CHECK(worst < 1.f, "%s: profile off by %.3f cents (vpo %.5f vs %.5f)", c.name, double(worst), double(f.voltsPerOct), c.vpo);
            CHECK(gateOn, "%s: gate open during the sweep", c.name);
            const double secs = double(blocks) * c.block / c.rate;
            CHECK(secs > 3.0 && secs < 5.0, "%s: took %.2f s", c.name, secs);
            CalFit got;
            CHECK(cal.takeResult(got) && got.voltsPerOct == f.voltsPerOct && !cal.takeResult(got), "%s: result handed over once", c.name);
            std::printf("calibration %-40s %.5f V/oct, %.3f Hz at 0 V, fit error %.2f ct, profile error %.3f ct, %.2f s\n", c.name,
                        double(f.voltsPerOct), double(f.hzAt0V), double(f.maxErrorCents), double(worst), secs);
        }
    }

    // The result tune: root, fifth, octave with the new tuning (C3 = Root).
    {
        SimVco vco;
        vco.vpo = 0.95; vco.hz0 = 140.0;
        CalibrationRun cal;
        cal.prepare(48000.0);
        std::vector<float> in(128);
        cal.start(48, true);
        std::vector<float> tune;
        float lastVolts = 0.f;
        for (int n = 0; n < 100000 && cal.running(); ++n) {
            for (float &s : in) s = vco.next(lastVolts);
            const CalibrationRun::Output o = cal.process(in.data(), 128);
            if (o.active) lastVolts = o.volts;
            if (cal.state() == CalState::Done && o.active && o.gate && (tune.empty() || std::fabs(tune.back() - o.volts) > 1e-4f)) tune.push_back(o.volts);
            if (cal.analysisPending()) cal.analyze();
        }
        CHECK(tune.size() == 3, "3 notes after a good run: %zu", tune.size());
        if (tune.size() == 3) {
            const float want[3] = {48.f, 55.f, 60.f};
            for (int i = 0; i < 3; ++i) {
                const float hz = float(vco.hz0 * std::exp2(double(tune[size_t(i)]) / vco.vpo));
                CHECK(std::fabs(cents(hz, noteHz(want[i]))) < 1.f, "tune note %d: %.2f Hz, want %.2f", i, double(hz), double(noteHz(want[i])));
            }
        }
    }

    // No signal (nothing patched), noise only, cancel.
    {
        CalibrationRun cal;
        cal.prepare(48000.0);
        runAll(cal, [](float) { return 0.f; }, 48000.0, 128);
        CHECK(cal.state() == CalState::NoSignal, "nothing patched: no signal (%d)", int(cal.state()));
        CalFit dummy;
        CHECK(!cal.takeResult(dummy), "no result to save");
        unsigned seed = 3;
        runAll(cal, [&](float) { seed = seed * 1664525u + 1013904223u; return float(double(seed >> 8) / 8388608.0 - 1.0) * 0.2f; }, 48000.0, 128);
        CHECK(cal.state() == CalState::Unstable, "noise: unstable (%d)", int(cal.state()));

        SimVco vco;
        cal.start(48, true);
        std::vector<float> in(128);
        for (int n = 0; n < 200; ++n) { for (float &s : in) s = vco.next(0.f); cal.process(in.data(), 128); if (cal.analysisPending()) cal.analyze(); }
        CHECK(cal.state() == CalState::Running, "running");
        cal.cancel();
        for (int n = 0; n < 4; ++n) { cal.process(in.data(), 128); if (cal.analysisPending()) cal.analyze(); }
        CHECK(!cal.running() && cal.state() == CalState::Idle, "cancelled");
    }

    std::printf(failures ? "test_calibration: %d failures\n" : "test_calibration: OK\n", failures);
    return failures ? 1 : 0;
}
