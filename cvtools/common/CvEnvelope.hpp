// CvEnvelope.hpp - an ADSR envelope run once per block, for CV outputs.
//
// Attack rises linearly to 1 over the attack time (from wherever it is, so a
// retrigger never jumps). Decay and release fall like an RC circuit, reaching
// 98 % of the way after their time. One step per block: the shortest stage is
// one block (ES Out draws a straight line across each block).
//
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cmath>
#include <cstdint>

namespace maquina::cv {

struct EnvSettings {
    float attackMs = 5.f;
    float decayMs = 200.f;
    float sustain = 0.7f;   // 0..1
    float releaseMs = 300.f;
};

constexpr float kEnvMinMs = 0.5f, kEnvMaxMs = 20000.f;

class CvEnvelope {
public:
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    void reset()
    {
        fStage = Stage::Idle;
        fLevel = 0.f;
    }

    // gate: the voice gate for this block; rising = a new gate started this block.
    float process(const EnvSettings &e, bool gate, bool rising, uint32_t frames, double sampleRate)
    {
        const double dt = double(frames) / sampleRate * 1000.0; // ms
        if (rising) fStage = Stage::Attack;
        else if (!gate && fStage != Stage::Idle) fStage = Stage::Release;

        const float sus = e.sustain < 0.f ? 0.f : e.sustain > 1.f ? 1.f : e.sustain;
        const auto rc = [&](float target, float ms) {
            const double tau = std::fmax(double(ms), double(kEnvMinMs)) / 4.0; // 98 % after `ms`
            fLevel += (target - fLevel) * float(1.0 - std::exp(-dt / tau));
        };
        switch (fStage) {
        case Stage::Attack:
            fLevel += float(dt / std::fmax(double(e.attackMs), double(kEnvMinMs)));
            if (fLevel >= 1.f) {
                fLevel = 1.f;
                fStage = Stage::Decay;
            }
            break;
        case Stage::Decay:
            rc(sus, e.decayMs);
            if (std::fabs(fLevel - sus) < 1e-4f) {
                fLevel = sus;
                fStage = Stage::Sustain;
            }
            break;
        case Stage::Sustain: fLevel = sus; break;
        case Stage::Release:
            rc(0.f, e.releaseMs);
            if (fLevel < 1e-4f) {
                fLevel = 0.f;
                fStage = Stage::Idle;
            }
            break;
        case Stage::Idle: fLevel = 0.f; break;
        }
        return fLevel;
    }

    float level() const { return fLevel; }
    Stage stage() const { return fStage; }

private:
    Stage fStage = Stage::Idle;
    float fLevel = 0.f;
};

} // namespace maquina::cv
