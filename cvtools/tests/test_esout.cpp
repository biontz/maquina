// End-to-end test of ES Out: CV plugins write to the bus, EsOutEngine renders the
// ES-3 pair, a (deliberately imperfect) host conversion turns it into 24-bit
// words, and the decoders below recover gates and ESX-8CV voltages from them.
#include "CvBus.hpp"
#include "CvSettings.hpp"
#include "EsOutEngine.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <unistd.h>
#include <vector>

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// A host that converts float -> 24 bit by truncating x8388607 (the worst case
// found for full mode; safe mode must not care).
static uint32_t hostWord(float f) { return uint32_t(int32_t(f * 8388607.f)) & 0xffffffu; }

static void decodeHeaders(float l, float r, uint8_t h[6])
{
    const uint32_t wl = hostWord(l), wr = hostWord(r);
    h[0] = uint8_t(wl >> 16); h[1] = uint8_t(wl >> 8); h[2] = uint8_t(wl);
    h[3] = uint8_t(wr >> 16); h[4] = uint8_t(wr >> 8); h[5] = uint8_t(wr);
}

// ESX-8CV byte stream -> the last DAC code received per channel.
struct Esx8CvDecoder {
    uint32_t low = 0, mid = 0;
    int state = -1;
    int code[8] = {-9999, -9999, -9999, -9999, -9999, -9999, -9999, -9999};
    void feed(uint8_t b)
    {
        if (b & 0x80) { low = b & 0x1f; state = 1; return; }
        if (state == 1) { mid = b & 0x1f; state = 2; return; }
        if (state == 2) {
            const int dac = ((b & 0x40) ? 4 : 0) + ((b >> 2) & 3);
            const uint32_t v = (uint32_t(b & 3) << 10) | (mid << 5) | low;
            code[dac] = int(v) - 2048;
            state = -1;
        }
    }
};

static HardwareSetup userRack()
{
    int errors = -1;
    const HardwareSetup hw = parseSettings("es5_pair = 7/8\nesx8gt_header = 2\nesx8cv_header = 4\n", &errors);
    CHECK(errors == 0, "settings errors %d", errors);
    return hw;
}

static std::string busName() { return "/maquina-cv-esout-" + std::to_string(getpid()); }

static void testEs5PairFromBus()
{
    const std::string name = busName();
    CvBus bus, voice;
    CHECK(bus.open(name.c_str()) && voice.open(name.c_str()) && voice.registerWriter("Voice 1"), "open");
    voice.write(kEs5GateFirst + 0, 1.f);   // ES-5 Gate 1
    voice.write(kEsx8GtFirst + 2, 1.f);    // ESX-8GT 3
    voice.write(kEsx8GtFirst + 7, 1.f);    // ESX-8GT 8
    voice.write(kEsx8CvFirst + 4, 2.f);    // ESX-8CV 5 = 2 V (pitch: steps)
    voice.write(kEsx8CvFirst + 0, -3.f);   // ESX-8CV 1 = -3 V

    EsOutEngine es;
    es.setSetup(userRack());
    es.setPair(3);
    CHECK(es.isEs5Pair(), "7/8 is the ES-5 pair");
    const uint32_t n = 128;
    std::vector<float> l(n), r(n);
    Esx8CvDecoder dec;
    for (int block = 0; block < 4; ++block) {
        es.process(bus, l.data(), r.data(), n, 0.0);
        for (uint32_t i = 0; i < n; ++i) {
            uint8_t h[6];
            decodeHeaders(l[i], r[i], h);
            CHECK(h[0] == 0x01, "GT1 = ES-5 gates %02x", h[0]);
            CHECK(h[1] == 0x84, "GT2 = ESX-8GT gates 3+8 %02x", h[1]); // lsb first
            // GT3/GT6 carry the host's rounding error (0x80 +-2), never data.
            CHECK(std::abs(int(h[2]) - 0x80) <= 2 && std::abs(int(h[5]) - 0x80) <= 2, "GT3/GT6 near 0x80 in safe mode: %02x %02x", h[2], h[5]);
            CHECK(h[4] == 0, "GT5 empty");
            dec.feed(h[3]); // GT4 = ESX-8CV
            if (failures > 10) return;
        }
    }
    const int want5 = int(std::nearbyint(2.f / kEsx8CvDefaultVoltsPerCode));
    const int want1 = int(std::nearbyint(-3.f / kEsx8CvDefaultVoltsPerCode));
    CHECK(dec.code[4] == want5, "ESX-8CV 5: %d want %d", dec.code[4], want5);
    CHECK(dec.code[0] == want1, "ESX-8CV 1: %d want %d", dec.code[0], want1);
    CHECK(dec.code[1] == 0 && dec.code[7] == 0, "unused ESX-8CV channels at 0 V: %d %d", dec.code[1], dec.code[7]);
    bus.close(); voice.close();
    shm_unlink(name.c_str());
}

static void testCvPair()
{
    const std::string name = busName() + "-cv";
    CvBus bus, lfo;
    CHECK(bus.open(name.c_str()) && lfo.open(name.c_str()) && lfo.registerWriter("LFO 1"), "open");
    HardwareSetup hw = userRack();
    hw.cal[kEs3First + 1] = {9.8f, 0.02f}; // ES-3 2 calibrated
    EsOutEngine es;
    es.setSetup(hw);
    es.setPair(0);
    CHECK(!es.isEs5Pair(), "1/2 is a CV pair");
    const uint32_t n = 64;
    std::vector<float> l(n), r(n);
    lfo.write(kEs3First + 0, 2.5f);
    lfo.write(kEs3First + 1, -1.f);
    es.process(bus, l.data(), r.data(), n, 0.0);
    CHECK(l[0] == 0.25f && l[n - 1] == 0.25f, "ES-3 1 steps to 2.5 V: %g", l[0]);
    CHECK(std::fabs(r[n - 1] * 9.8f + 0.02f - -1.f) < 1e-6f, "ES-3 2 calibrated -1 V: %g", r[n - 1]);
    // Smooth values ramp across the block and end on the target.
    lfo.write(kEs3First + 0, 5.f, true);
    es.process(bus, l.data(), r.data(), n, 0.0);
    CHECK(l[0] > 0.25f && l[0] < 0.26f && l[n - 1] == 0.5f, "ramp %g .. %g", l[0], l[n - 1]);
    bool monotonic = true;
    for (uint32_t i = 1; i < n; ++i) monotonic &= l[i] >= l[i - 1];
    CHECK(monotonic, "ramp monotonic");
    // Nobody writing: back to 0 V once the slot is stale.
    lfo.unregisterWriter();
    es.process(bus, l.data(), r.data(), n, 0.0);
    CHECK(l[n - 1] == 0.f && std::fabs(r[n - 1] * 9.8f + 0.02f) < 1e-6f, "released sockets -> calibrated 0 V: %g %g", l[n - 1], r[n - 1]);
    bus.close(); lfo.close();
    shm_unlink(name.c_str());
}

static void testWalkAndDc()
{
    CvBus none; // test modes need no bus
    EsOutEngine es;
    es.setSetup(userRack());
    const uint32_t n = 32;
    std::vector<float> l(n), r(n);
    // Walk at t = 1.0 s: step 2 (third socket of every group).
    es.setTest(TestMode::Walk, 0.f);
    es.setPair(1); // ES-3 3/4: socket ES-3 3 is channel 2 -> high
    es.process(none, l.data(), r.data(), n, 1.0);
    CHECK(l[0] == 0.5f && r[0] == 0.f, "walk ES-3 3 high: %g %g", l[0], r[0]);
    es.setPair(3);
    es.process(none, l.data(), r.data(), n, 1.0);
    uint8_t h[6];
    decodeHeaders(l[0], r[0], h);
    CHECK(h[0] == 0x04 && h[1] == 0x04, "walk gate 3 on GT1 and ESX-8GT: %02x %02x", h[0], h[1]);
    // DC 5 V: all gates on.
    es.setTest(TestMode::Dc, 5.f);
    es.process(none, l.data(), r.data(), n, 0.0);
    decodeHeaders(l[0], r[0], h);
    CHECK(h[0] == 0xff && h[1] == 0xff, "dc gates %02x %02x", h[0], h[1]);
}

static void testRamp()
{
    CvBus none;
    EsOutEngine es;
    es.setSetup(userRack());
    es.setPair(0);
    es.setTest(TestMode::Ramp, 0.f);
    const uint32_t n = 64;
    std::vector<float> l(n), r(n);
    float lo = 1e9f, hi = -1e9f, prev = 0.f, maxStep = 0.f;
    for (int b = 0; b < 48000 * 8 / int(n); ++b) {
        es.process(none, l.data(), r.data(), n, 100.0 + double(b) * n / 48000.0);
        for (float v : l) {
            const float volts = v * 10.f;
            lo = std::fmin(lo, volts); hi = std::fmax(hi, volts);
            if (b > 0) maxStep = std::fmax(maxStep, std::fabs(volts - prev));
            prev = volts;
        }
    }
    CHECK(lo > -5.01f && lo < -4.99f && hi > 4.99f && hi < 5.01f, "ramp range %g..%g V", lo, hi);
    CHECK(maxStep < 0.01f, "ramp has no jumps (max step %g V)", maxStep);
}

static void testPairFinder()
{
    CvBus none;
    const uint32_t n = 16;
    std::vector<float> l(n), r(n);
    EsOutEngine pairs[4];
    for (int p = 0; p < 4; ++p) {
        pairs[p].setSetup(userRack());
        pairs[p].setPair(p);
        pairs[p].setTest(TestMode::PairFinder, 0.f);
    }
    // t = 13.5 s: pair 2 (5/6) is being tested, gate 6 (13 & 7 = 5).
    CHECK(EsOutEngine::finderPair(13.5) == 1, "finder pair at 13.5 s: %d", EsOutEngine::finderPair(13.5));
    for (int p = 0; p < 4; ++p) {
        pairs[p].process(none, l.data(), r.data(), n, 13.5);
        uint8_t h[6];
        decodeHeaders(l[0], r[0], h);
        if (p == 1)
            CHECK(h[0] == 0x20 && h[1] == 0x20, "finder pair %d gate 6: %02x %02x", p, h[0], h[1]);
        else
            CHECK(l[0] == 0.f && r[0] == 0.f, "finder: pair %d silent", p);
    }
}

static void testSettingsFile()
{
    int errors = 0;
    HardwareSetup hw = parseSettings("# comment\nes5_pair = 5/6  # jumper 3\nesx8gt_header = 2\nesx8cv_header = 9\nbogus = 1\ncal ES-3 2 = 9.9 0.01\ncal ES-5 Gate 1 = 1 0\n", &errors);
    CHECK(hw.es5Pair == 2 && hw.esx8GtHeader == 2 && hw.esx8CvHeader == 0, "parsed values");
    CHECK(errors == 3, "3 bad lines (header 9, bogus key, cal on a gate): %d", errors);
    CHECK(hw.cal[kEs3First + 1].voltsPerUnit == 9.9f, "cal parsed");
    parseSettings("cv_gate_volts = nan\ncal ES-3 1 = inf 0\ncal ES-3 2 = 10 nan\n", &errors);
    CHECK(errors == 3, "nan/inf rejected: %d", errors);
    const HardwareSetup back = parseSettings(formatSettings(hw), &errors);
    CHECK(errors == 0 && back.es5Pair == 2 && back.esx8GtHeader == 2 && back.cal[kEs3First + 1].offsetVolts == 0.01f, "round trip");
    const std::string path = "/tmp/maquina-cv-test-" + std::to_string(getpid()) + ".conf";
    CHECK(saveSettings(userRack(), path), "save");
    const HardwareSetup loaded = loadSettings(path, &errors);
    CHECK(errors == 0 && loaded.esx8CvHeader == 4 && loaded.esx8GtHeader == 2 && loaded.es5Pair == 3, "load");
    std::remove(path.c_str());
    const HardwareSetup missing = loadSettings(path, &errors);
    CHECK(missing.es5Pair == 3 && missing.esx8CvHeader == 0, "missing file -> defaults");
}

int main()
{
    testEs5PairFromBus();
    testCvPair();
    testWalkAndDc();
    testRamp();
    testPairFinder();
    testSettingsFile();
    std::printf(failures ? "test_esout: %d failures\n" : "test_esout: OK\n", failures);
    return failures ? 1 : 0;
}
