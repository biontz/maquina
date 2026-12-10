// CvWrite.hpp - helpers the CV plugins share for writing their outputs to the bus:
// a gate or a voltage sent to any socket, and letting go of a socket the user
// moved an output away from.
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "CvBus.hpp"
#include "CvSockets.hpp"

namespace maquina::cv {

// A gate on any socket: gate sockets get 1/0, CV sockets cvGateVolts / 0 V.
inline void writeGate(CvBus &bus, int socket, bool on, float cvGateVolts)
{
    if (socket <= kSocketOff) return;
    if (socketInfo(socket).kind == SocketKind::Gate)
        bus.write(socket, on ? 1.f : 0.f);
    else
        bus.write(socket, on ? cvGateVolts : 0.f);
}

// A voltage on any socket: CV sockets get the volts, gate sockets are on from
// half the gate level up.
inline void writeVolts(CvBus &bus, int socket, float volts, bool smooth, float cvGateVolts)
{
    if (socket <= kSocketOff) return;
    if (socketInfo(socket).kind == SocketKind::Gate)
        bus.write(socket, volts >= 0.5f * cvGateVolts ? 1.f : 0.f);
    else
        bus.write(socket, volts, smooth);
}

// Remembers which socket an output used, and releases the old one when the user
// picks another (its output then drops to 0 V / off at once). Real-time safe.
struct OutputSocket {
    int last = kSocketOff;

    void follow(CvBus &bus, int socket)
    {
        if (socket == last) return;
        if (last != kSocketOff) bus.release(last);
        last = socket;
    }
};

// A pulse of at least one block that always has a low block before it, so two
// pulses in a row stay two pulses even when ES Out sees one value per block.
class BlockPulse {
public:
    void trigger(uint32_t samples)
    {
        fPending = true;
        fPendingLen = samples;
    }

    void clear()
    {
        fPending = false;
        fRemaining = 0;
        fLastOut = false;
    }

    bool high() const { return fLastOut; }

    // State for this block.
    bool next(uint32_t frames)
    {
        bool out = false;
        if (fPending && fLastOut) {
            out = false; // gap first
            fRemaining = 0;
        } else if (fPending) {
            fPending = false;
            fRemaining = fPendingLen;
            out = true;
        } else
            out = fRemaining > 0;
        if (out) fRemaining = fRemaining > frames ? fRemaining - frames : 0;
        fLastOut = out;
        return out;
    }

private:
    bool fPending = false;
    bool fLastOut = false;
    uint32_t fPendingLen = 0;
    uint32_t fRemaining = 0;
};

} // namespace maquina::cv
