// CvMacroEngine.hpp - CV Macro: 8 knobs, each sent as a CV to a socket of the
// user's choice. The knobs are plain plugin parameters, so host modulators
// (Bitwig), automation / macros (Ableton) or the Zynthian sequencer (MIDI learn,
// or a CC number per knob) can move them.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvBus.hpp"
#include "CvSockets.hpp"

#include <cmath>
#include <cstdint>

namespace maquina::cv {

constexpr int kMacroChannels = 8;

enum class MacroRange : int { Uni5 = 0, Uni10, Bi5, Bi10, Bi2_5, Uni8, Count };
constexpr int kNumMacroRanges = int(MacroRange::Count);

inline void macroRangeVolts(MacroRange r, float &lo, float &hi)
{
    switch (r) {
    case MacroRange::Uni5: lo = 0.f; hi = 5.f; break;
    case MacroRange::Uni10: lo = 0.f; hi = 10.f; break;
    case MacroRange::Bi5: lo = -5.f; hi = 5.f; break;
    case MacroRange::Bi10: lo = -10.f; hi = 10.f; break;
    case MacroRange::Bi2_5: lo = -2.5f; hi = 2.5f; break;
    case MacroRange::Uni8: lo = 0.f; hi = 8.f; break; // 8 octaves at 1 V/oct
    default: lo = 0.f; hi = 5.f; break;
    }
}

struct MacroChannel {
    float value = 0.f;     // knob 0..1
    int socket = kSocketOff;
    MacroRange range = MacroRange::Uni5;
    float slewMs = 0.f;    // time constant, 0 = none
    int cc = 0;            // MIDI CC 1..119 that moves the knob, 0 = off
};

class CvMacroEngine {
public:
    MacroChannel ch[kMacroChannels];

    void reset()
    {
        for (int i = 0; i < kMacroChannels; ++i) fPrimed[i] = false;
    }

    // MIDI CC from the host (Zynthian sequencer, a MIDI clip): moves every knob
    // listening to that CC. Returns true if a knob changed (so the plugin can
    // tell the host the new value).
    bool midiCc(int cc, int value, bool changed[kMacroChannels])
    {
        bool any = false;
        for (int i = 0; i < kMacroChannels; ++i) {
            changed[i] = cc > 0 && ch[i].cc == cc;
            if (changed[i]) {
                ch[i].value = float(value) / 127.f;
                any = true;
            }
        }
        return any;
    }

    // Volts a knob asks for (before slew).
    static float targetVolts(const MacroChannel &c)
    {
        float lo, hi;
        macroRangeVolts(c.range, lo, hi);
        const float v = c.value < 0.f ? 0.f : c.value > 1.f ? 1.f : c.value;
        return lo + (hi - lo) * v;
    }

    // Once per block: slew and write to the bus. Gate sockets get on/off at half
    // the knob. A socket the knob left is released at once.
    void process(CvBus &bus, uint32_t frames, double sampleRate)
    {
        for (int i = 0; i < kMacroChannels; ++i) {
            MacroChannel &c = ch[i];
            if (c.socket != fLastSocket[i]) {
                if (fLastSocket[i] != kSocketOff) bus.release(fLastSocket[i]);
                fLastSocket[i] = c.socket;
            }
            const float target = targetVolts(c);
            if (!fPrimed[i] || c.slewMs <= 0.f) {
                fOut[i] = target;
                fPrimed[i] = true;
            } else {
                const double tau = double(c.slewMs) * 0.001 * sampleRate;
                const float a = float(1.0 - std::exp(-double(frames) / tau));
                fOut[i] += (target - fOut[i]) * a;
            }
            if (c.socket == kSocketOff) continue;
            if (socketInfo(c.socket).kind == SocketKind::Gate)
                bus.write(c.socket, c.value >= 0.5f ? 1.f : 0.f);
            else
                bus.write(c.socket, fOut[i], true); // modulation: ES Out ramps across the block
        }
        bus.heartbeat();
    }

    float outputVolts(int i) const { return fOut[i]; }

private:
    float fOut[kMacroChannels] = {};
    bool fPrimed[kMacroChannels] = {};
    int fLastSocket[kMacroChannels] = {};
};

} // namespace maquina::cv
