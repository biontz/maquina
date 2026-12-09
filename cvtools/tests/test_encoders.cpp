// Bit-exact test of EsEncoders.hpp against Expert Sleepers' original Pd sources.
#include "EsEncoders.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

void refEs5(const float *const in[6], float *outL, float *outR, long n);
struct RefEsx8Cv;
RefEsx8Cv *refEsx8CvNew();
void refEsx8CvFree(RefEsx8Cv *r);
void refEsx8Cv(RefEsx8Cv *r, const float *const in[8], float *out, long n);

using namespace maquina::cv;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; if (failures < 20) { std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } } while (0)

static bool sameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

static void testEs5AllWords()
{
    // Every 24-bit word must survive float conversion exactly, and the float must
    // map back to the word at the 2^23 scale (what a 24-bit-transparent path does).
    for (uint32_t w = 0; w < (1u << 24); ++w) {
        const float f = es5WordToFloat(w);
        const int32_t back = int32_t(double(f) * 8388608.0);
        CHECK((uint32_t(back) & 0xffffffu) == w, "word %06x", w);
        if (failures) return;
    }
}

static void testEs5AgainstReference()
{
    std::mt19937 rng(1234);
    const long n = 4096;
    std::vector<float> in[6], refL(n), refR(n);
    for (auto &v : in) {
        v.resize(n);
        for (auto &x : v) x = float(rng() % 256);
    }
    // Edge values, including out-of-range inputs the original clamps.
    for (int i = 0; i < 6; ++i) { in[i][0] = 0; in[i][1] = 255; in[i][2] = 128; in[i][3] = 127; in[i][4] = -3; in[i][5] = 300; }
    const float *p[6];
    for (int i = 0; i < 6; ++i) p[i] = in[i].data();
    refEs5(p, refL.data(), refR.data(), n);
    for (long s = 0; s < n; ++s) {
        uint8_t h[6];
        for (int i = 0; i < 6; ++i) h[i] = uint8_t(std::max(0.f, std::min(255.f, in[i][s])));
        const StereoSample o = es5Encode(h);
        CHECK(sameBits(o.l, refL[s]) && sameBits(o.r, refR[s]), "es5 frame %ld: %a %a vs %a %a", s, o.l, o.r, refL[s], refR[s]);
    }
}

static void testEsx8CvAgainstReference()
{
    std::mt19937 rng(99);
    std::uniform_real_distribution<float> dist(-2200.f, 2200.f); // includes clamped values
    RefEsx8Cv *ref = refEsx8CvNew();
    Esx8CvEncoder enc;
    const int blocks[] = {64, 1, 7, 128, 33, 256, 5, 2, 97};
    for (int rep = 0; rep < 40; ++rep)
        for (int n : blocks) {
            std::vector<float> in[8], refOut(n);
            for (auto &v : in) { v.resize(n); for (auto &x : v) x = dist(rng); }
            const float *p[8];
            for (int i = 0; i < 8; ++i) p[i] = in[i].data();
            refEsx8Cv(ref, p, refOut.data(), n);
            for (int s = 0; s < n; ++s) {
                float vals[8];
                for (int i = 0; i < 8; ++i) vals[i] = in[i][s];
                const uint8_t b = enc.next(vals);
                CHECK(float(b) == refOut[s], "esx8cv rep %d n %d s %d: %u vs %g", rep, n, s, b, refOut[s]);
            }
        }
    refEsx8CvFree(ref);
}

// Safe mode must survive every float->int conversion a host may use.
static void testEs5SafeModeSurvivesHostConversions()
{
    using Conv = uint32_t (*)(float);
    struct { const char *name; Conv conv; } convs[] = {
        {"S24 round x8388607", [](float f) { return uint32_t(int32_t(lrintf(f * 8388607.f))); }},
        {"S24 trunc x8388607", [](float f) { return uint32_t(int32_t(f * 8388607.f)); }},
        {"S24 round x8388608", [](float f) { double v = std::nearbyint(double(f) * 8388608.0); return uint32_t(int32_t(std::fmin(v, 8388607.0))); }},
        {"S32 round x2147483647", [](float f) { return uint32_t(int32_t(std::nearbyint(double(f) * 2147483647.0)) >> 8); }},
        {"S32 trunc x2147483647", [](float f) { return uint32_t(int32_t(double(f) * 2147483647.0) >> 8); }},
        {"S32 trunc x2^31 clip", [](float f) { return uint32_t(int32_t(std::fmin(double(f) * 2147483648.0, 2147483647.0)) >> 8); }},
        {"dither +2 LSB", [](float f) { return uint32_t(int32_t(lrint(double(f) * 8388608.0 + 2))); }},
        {"dither -2 LSB", [](float f) { return uint32_t(int32_t(lrint(double(f) * 8388608.0 - 2))); }},
    };
    for (auto &c : convs)
        for (uint32_t hi = 0; hi < 65536; ++hi) {
            const uint8_t h[6] = {uint8_t(hi >> 8), uint8_t(hi), 0x11, uint8_t(hi), uint8_t(hi >> 8), 0xee};
            const StereoSample o = es5EncodeSafe(h);
            const uint32_t l = c.conv(o.l) & 0xffffffu, r = c.conv(o.r) & 0xffffffu;
            CHECK((l >> 8) == hi && (r >> 8) == ((hi & 0xff) << 8 | hi >> 8), "%s hi %04x", c.name, hi);
        }
    CHECK(!es5HeaderUsableInSafeMode(3) && !es5HeaderUsableInSafeMode(6) && es5HeaderUsableInSafeMode(2), "usable headers");
}

static void testGates()
{
    bool g[8] = {true, false, false, false, false, false, false, true};
    CHECK(gatesToByte(g) == 0x81, "lsb-first");
    bool h[8] = {true, true, false, false, false, false, false, false};
    CHECK(gatesToByte(h) == 0x03 && gatesToByte(h, true) == 0xc0, "order");
}

int main()
{
    testEs5AllWords();
    testEs5AgainstReference();
    testEsx8CvAgainstReference();
    testEs5SafeModeSurvivesHostConversions();
    testGates();
    std::printf(failures ? "test_encoders: %d failures\n" : "test_encoders: OK\n", failures);
    return failures ? 1 : 0;
}
