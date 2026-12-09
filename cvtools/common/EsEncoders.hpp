// EsEncoders.hpp - Expert Sleepers ES-5 / ESX-8CV / ESX-8GT data encoders.
//
// Ported from Expert Sleepers' Pd externals es5encoder~ and esx8cvencoder~
// (https://github.com/expertsleepersltd/externals, commit f0fb88a), which are
//   Copyright (c) 2014 Expert Sleepers Ltd, MIT licence:
//   Permission is hereby granted, free of charge, to any person obtaining a copy
//   of this software and associated documentation files (the "Software"), to deal
//   in the Software without restriction, including without limitation the rights
//   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//   copies of the Software, and to permit persons to whom the Software is
//   furnished to do so, subject to the following conditions: The above copyright
//   notice and this permission notice shall be included in all copies or
//   substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS",
//   WITHOUT WARRANTY OF ANY KIND.
// The output must stay bit-exact the same as the originals (tests/test_encoders.cpp).
//
// SPDX-License-Identifier: GPL-3.0-only (this file as part of Maquina CV Tools)
#pragma once

#include <algorithm>
#include <cstdint>

namespace maquina::cv {

// ES-5 stream: 6 header bytes per sample frame. Headers 1-3 are the high, middle
// and low byte of the left channel's 24-bit word, headers 4-6 those of the right.
// Header 1 also drives the ES-5's own 8 gate outputs.
constexpr int kEs5Headers = 6;

// 24-bit two's-complement word -> float in [-1, 1), exactly as es5encoder~ does
// (bits / 2^23; every 24-bit value is exact in a float).
inline float es5WordToFloat(uint32_t bits)
{
    bits &= 0xffffffu;
    if (bits & 0x800000u)
        return float(0xffffffu & uint32_t(-int32_t(bits))) / -8388608.0f;
    return float(bits) / 8388608.0f;
}

struct StereoSample {
    float l = 0.f, r = 0.f;
};

inline StereoSample es5Encode(const uint8_t headers[kEs5Headers])
{
    const uint32_t l = (uint32_t(headers[0]) << 16) | (uint32_t(headers[1]) << 8) | headers[2];
    const uint32_t r = (uint32_t(headers[3]) << 16) | (uint32_t(headers[4]) << 8) | headers[5];
    return {es5WordToFloat(l), es5WordToFloat(r)};
}

// Safe mode: headers 3 and 6 (the low bytes) are not used and held at 0x80, so a
// host whose float->int conversion is off by a few LSBs (x8388607 scaling,
// truncation, rounding, 32-bit paths, dither) never changes headers 1, 2, 4, 5.
// Use full mode (es5Encode with all 6 headers) only on a verified bit-exact path.
// Header 1 = ES-5's own gates; expanders then belong on headers 2, 4 or 5.
constexpr uint8_t kEs5SafeLowByte = 0x80;

inline bool es5HeaderUsableInSafeMode(int header1Based) { return header1Based != 3 && header1Based != 6; }

inline StereoSample es5EncodeSafe(const uint8_t headers[kEs5Headers])
{
    const uint8_t h[kEs5Headers] = {headers[0], headers[1], kEs5SafeLowByte, headers[3], headers[4], kEs5SafeLowByte};
    return es5Encode(h);
}

// ESX-8GT: one header byte = 8 gates. The bit order is not documented by Expert
// Sleepers, so it is selectable and verified on the hardware.
inline uint8_t gatesToByte(const bool gates[8], bool msbFirst = false)
{
    uint8_t b = 0;
    for (int i = 0; i < 8; ++i)
        if (gates[i])
            b |= uint8_t(1u << (msbFirst ? 7 - i : i));
    return b;
}

// ESX-8CV: eight 12-bit DAC values, time-multiplexed into one header byte stream.
// Input per channel: -2048..2047 (code 0 = 0 V); one call per sample frame.
class Esx8CvEncoder {
public:
    void reset()
    {
        fPhase = 0;
        fValue = 0;
    }

    // values: 8 channels in DAC codes (fractions are truncated like the original).
    uint8_t next(const float values[8])
    {
        int phase = fPhase & ~1; // not "SMUX proof": phase advances by 2
        const int state = (phase >> 1) & 3;
        const int dac = (phase >> 3) & 7;
        if (state == 0) {
            const double s = values[dac];
            fValue = uint32_t(2048 + int32_t(std::max(-2048.0, std::min(2047.0, s))));
        }
        phase += 2;
        if ((phase & 7) == 6)
            phase += 2;
        fPhase = phase & 63;

        const uint32_t out = (state == 0) ? (0x80u | (fValue & 0x1fu))
            : (state == 1)                ? ((fValue >> 5) & 0x1fu)
                                          : (((dac > 3) ? 0x40u : 0x20u) | (fValue >> 10) | uint32_t((dac & 3) << 2));
        return uint8_t(out);
    }

private:
    int fPhase = 0;
    uint32_t fValue = 0;
};

} // namespace maquina::cv
