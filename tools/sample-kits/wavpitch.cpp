// wavpitch FILE... : prints "<hz>\t<file>" (hz 0 = no clear pitch). Mono mix, skips the attack.
#include "CvPitchDetect.hpp"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
#include <cmath>
#include <algorithm>
static bool readWav(const char *p, std::vector<float> &out, double &rate) {
    FILE *f = fopen(p, "rb"); if (!f) return false;
    std::vector<uint8_t> b; uint8_t buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    if (b.size() < 12 || memcmp(&b[0], "RIFF", 4) || memcmp(&b[8], "WAVE", 4)) return false;
    int fmt = 0, ch = 0, bits = 0; size_t pos = 12; const uint8_t *data = nullptr; size_t dlen = 0;
    auto u16 = [&](size_t o) { return uint32_t(b[o] | b[o + 1] << 8); };
    auto u32 = [&](size_t o) { return uint32_t(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | uint32_t(b[o + 3]) << 24); };
    while (pos + 8 <= b.size()) {
        uint32_t len = u32(pos + 4);
        if (!memcmp(&b[pos], "fmt ", 4)) { fmt = u16(pos + 8); ch = u16(pos + 10); rate = u32(pos + 12); bits = u16(pos + 22);
            if (fmt == 0xFFFE) fmt = u16(pos + 32); }
        else if (!memcmp(&b[pos], "data", 4)) { data = &b[pos + 8]; dlen = std::min<size_t>(len, b.size() - pos - 8); }
        pos += 8 + len + (len & 1);
    }
    if (!data || !ch) return false;
    int bps = bits / 8; size_t frames = dlen / (bps * ch);
    out.resize(frames);
    for (size_t i = 0; i < frames; ++i) {
        double s = 0;
        for (int c = 0; c < ch; ++c) {
            const uint8_t *q = data + (i * ch + c) * bps; double v = 0;
            if (fmt == 3 && bits == 32) { float x; memcpy(&x, q, 4); v = x; }
            else if (bits == 16) v = int16_t(q[0] | q[1] << 8) / 32768.0;
            else if (bits == 24) v = (int32_t(uint32_t(q[0]) << 8 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 24) >> 8) / 8388608.0;
            else if (bits == 32) v = int32_t(u32(q - &b[0])) / 2147483648.0;
            s += v;
        }
        out[i] = float(s / ch);
    }
    return true;
}
int main(int argc, char **argv) {
    for (int a = 1; a < argc; ++a) {
        std::vector<float> x; double rate = 44100; float hz = 0;
        if (readWav(argv[a], x, rate)) {
            size_t skip = size_t(0.04 * rate), len = std::min(x.size() - std::min(x.size(), skip), size_t(1.0 * rate));
            if (len > 0) hz = maquina::cv::detectPitch(x.data() + skip, len, rate, 25.f, 2500.f);
        }
        // lowest strong spectral peak (40..1500 Hz), Hann window, 16384 samples after the attack
        float low = 0;
        if (!x.empty()) {
            size_t N = 16384, skip = std::min(x.size() - 1, size_t(0.06 * rate));
            std::vector<double> w(N, 0.0);
            for (size_t i = 0; i < N && skip + i < x.size(); ++i) w[i] = x[skip + i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / (N - 1)));
            size_t k0 = size_t(40.0 * N / rate), k1 = size_t(1500.0 * N / rate);
            std::vector<double> mag(k1 + 2, 0.0); double mx = 0;
            for (size_t k = k0; k <= k1 + 1; ++k) {
                double re = 0, im = 0, ph = 2 * M_PI * k / N;
                for (size_t i = 0; i < N; ++i) { re += w[i] * std::cos(ph * i); im -= w[i] * std::sin(ph * i); }
                mag[k] = std::hypot(re, im); mx = std::max(mx, mag[k]);
            }
            for (size_t k = k0 + 1; k <= k1 && mx > 0; ++k)
                if (mag[k] > 0.25 * mx && mag[k] >= mag[k - 1] && mag[k] >= mag[k + 1]) {
                    double a = mag[k - 1], b = mag[k], c = mag[k + 1], d = 0.5 * (a - c) / (a - 2 * b + c);
                    low = float((k + d) * rate / N); break;
                }
        }
        printf("%.2f\t%.2f\t%s\n", hz, low, argv[a]);
    }
}
