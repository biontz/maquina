// CvPitchDetect.hpp - pitch of a steady VCO tone (sine, triangle, saw, square,
// pulse) for CV Voice's calibration: YIN (de Cheveigne & Kawahara 2002) with
// parabolic interpolation, run on several windows of a recording, median.
//
// Not real-time code: it is O(window * max lag) per window and runs on CV
// Voice's background thread (cvtools/docs/calibration.md).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace maquina::cv {

constexpr float kPitchMinHz = 20.f, kPitchMaxHz = 5000.f;

// RMS of a recording (level check: no signal = no pitch).
inline float rmsOf(const float *x, size_t n)
{
    double s = 0.0;
    for (size_t i = 0; i < n; ++i) s += double(x[i]) * double(x[i]);
    return n ? float(std::sqrt(s / double(n))) : 0.f;
}

// One window: x[0 .. w + maxLag). Returns Hz, or 0 when no period is clear.
inline float yinWindow(const float *x, size_t w, size_t minLag, size_t maxLag, double sampleRate, std::vector<float> &d)
{
    d.assign(maxLag + 1, 0.f);
    for (size_t tau = 1; tau <= maxLag; ++tau) {
        double s = 0.0;
        for (size_t i = 0; i < w; ++i) {
            const double diff = double(x[i]) - double(x[i + tau]);
            s += diff * diff;
        }
        d[tau] = float(s);
    }
    // cumulative mean normalised difference
    d[0] = 1.f;
    double run = 0.0;
    for (size_t tau = 1; tau <= maxLag; ++tau) {
        run += d[tau];
        d[tau] = run > 0.0 ? float(d[tau] * double(tau) / run) : 1.f;
    }
    // first dip under the threshold (then its local minimum), else the global minimum
    constexpr float kThreshold = 0.12f;
    size_t best = 0;
    for (size_t tau = std::max<size_t>(minLag, 2); tau < maxLag; ++tau)
        if (d[tau] < kThreshold) {
            while (tau + 1 < maxLag && d[tau + 1] < d[tau]) ++tau;
            best = tau;
            break;
        }
    if (best == 0) {
        float m = 1e9f;
        for (size_t tau = std::max<size_t>(minLag, 2); tau < maxLag; ++tau)
            if (d[tau] < m) { m = d[tau]; best = tau; }
        if (m > 0.35f) return 0.f; // aperiodic (noise, nothing patched)
    }
    // parabolic interpolation around the dip
    double t = double(best);
    if (best > 1 && best < maxLag) {
        const double a = d[best - 1], b = d[best], c = d[best + 1];
        const double den = a - 2.0 * b + c;
        if (std::fabs(den) > 1e-12) t += 0.5 * (a - c) / den;
    }
    return t > 0.0 ? float(sampleRate / t) : 0.f;
}

// Refine a period estimate over many periods: the difference function at the
// lag of m whole periods, its minimum interpolated, divided by m. m doubles
// (2, 4, 8 ...) as far as the recording allows, each step searching a few
// samples around the lag the previous step predicts, so the error never
// outgrows the search. The interpolation error shrinks by m: a 1 kHz tone at
// 48 kHz is measured to a small fraction of a cent.
inline float refinePitch(const float *x, size_t n, double sampleRate, float hz)
{
    double period = sampleRate / double(hz);
    const size_t w = n / 2;
    if (period < 2.0) return hz;
    const auto diff = [&](long lag) {
        double s = 0.0;
        for (size_t i = 0; i < w; ++i) {
            const double d = double(x[i]) - double(x[size_t(long(i) + lag)]);
            s += d * d;
        }
        return s;
    };
    for (double m = 1.0;; m *= 2.0) {
        const long centre = long(std::lround(m * period));
        if (centre < 4 || size_t(centre) + 4 + w >= n) break;
        long best = centre;
        double bestD = diff(centre);
        for (long lag = centre - 3; lag <= centre + 3; ++lag) {
            if (lag == centre) continue;
            const double d = diff(lag);
            if (d < bestD) { bestD = d; best = lag; }
        }
        const double a = diff(best - 1), c = diff(best + 1), den = a - 2.0 * bestD + c;
        const double lag = double(best) + (std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0);
        const double p = lag / m;
        if (std::fabs(std::log2(p / period)) > 0.01) break; // jumped to another multiple: keep the last
        period = p;
    }
    return float(sampleRate / period);
}

// Pitch of a recording: YIN on up to 9 windows spread over it, the median of the
// windows that found one (at least half of them must), refined over the whole
// recording. Returns 0 for no pitch.
inline float detectPitch(const float *x, size_t n, double sampleRate, float minHz = kPitchMinHz, float maxHz = kPitchMaxHz)
{
    const size_t maxLag = size_t(std::ceil(sampleRate / double(minHz)));
    const size_t minLag = std::max<size_t>(2, size_t(std::floor(sampleRate / double(maxHz))));
    const size_t w = std::max<size_t>(maxLag, size_t(sampleRate * 0.025)); // >= one lowest period, >= 25 ms
    if (n < w + maxLag + 1) return 0.f;
    const size_t span = n - (w + maxLag + 1);
    constexpr int kWindows = 9;
    std::vector<float> d, found;
    for (int k = 0; k < kWindows; ++k) {
        const size_t at = span * size_t(k) / size_t(kWindows - 1);
        const float hz = yinWindow(x + at, w, minLag, maxLag, sampleRate, d);
        if (hz >= minHz && hz <= maxHz) found.push_back(hz);
    }
    if (found.size() < size_t(kWindows + 1) / 2) return 0.f;
    std::sort(found.begin(), found.end());
    return refinePitch(x, n, sampleRate, found[found.size() / 2]);
}

} // namespace maquina::cv
