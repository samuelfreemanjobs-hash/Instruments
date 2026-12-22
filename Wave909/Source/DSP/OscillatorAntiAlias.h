#pragma once

#include <algorithm>
#include <cmath>

namespace wave909::dsp
{

/** Pitch-aware one-pole smoothing on bright wavetable energy (high phase inc). */
class OscillatorAntiAlias final
{
public:
    void reset() noexcept { state_ = 0.0f; }

    float process (float input, double phaseIncCycles) noexcept
    {
        phaseIncCycles = std::max (phaseIncCycles, 1.0e-12);
        const float excess = std::max (0.0f, static_cast<float> (phaseIncCycles * 2048.0) - 0.55f);
        const float alpha = std::exp (-0.58f * excess);
        state_ = alpha * state_ + (1.0f - alpha) * input;
        return state_;
    }

private:
    float state_ = 0.0f;
};

} // namespace wave909::dsp