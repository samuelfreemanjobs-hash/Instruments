#pragma once

#include <algorithm>
#include <cmath>

namespace wave909::dsp
{

/** Pitch-aware one-pole low-pass: bypass at low phase increment, stronger smoothing as pitch rises. */
class OscillatorAntiAlias final
{
public:
    void reset() noexcept { state_ = 0.0f; }

    void seed (float value) noexcept { state_ = value; }

    float process (float input, double phaseIncCycles) noexcept
    {
        phaseIncCycles = std::max (phaseIncCycles, 1.0e-12);
        const float excess = std::max (0.0f, static_cast<float> (phaseIncCycles * 2048.0) - 0.55f);

        if (excess <= 0.0f)
        {
            state_ = input;
            return input;
        }

        const float ramp = std::min (1.0f, std::max (0.0f, (excess - 3.5f) / 18.0f));
        if (ramp <= 0.0f)
        {
            state_ = input;
            return input;
        }

        const float retention = (1.0f - std::exp (-0.28f * std::min (excess, 40.0f))) * ramp;
        const float a = std::clamp (retention, 0.0f, 0.30f);
        state_ = a * state_ + (1.0f - a) * input;
        return state_;
    }

private:
    float state_ = 0.0f;
};

} // namespace wave909::dsp