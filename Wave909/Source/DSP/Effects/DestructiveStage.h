#pragma once

#include "DSP/TwoTimesNonlinear.h"

#include <algorithm>
#include <cmath>

namespace wave909::dsp
{

class DestructiveStage final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    }

    void reset() noexcept
    {
        holdCounter_ = 0;
        heldSample_ = 0.0f;
        saturate2x_.reset();
    }

    float process (float input, float driveNorm, float crushNorm, bool destructive) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        if (! destructive)
        {
            const float gain = 1.0f + driveNorm * 0.5f;
            if (driveNorm <= 0.35f)
                return std::tanh (input * gain);
            return saturate2x_.process (input, [gain] (float x) noexcept { return std::tanh (x * gain); });
        }

        const float gain = 1.0f + driveNorm * 8.0f;
        const float driven = saturate2x_.process (input, [gain] (float x) noexcept { return std::tanh (x * gain); });
        const float crushed = quantize (driven, crushNorm);

        const int holdSamples = 1 + static_cast<int> (crushNorm * 24.0f);
        if (++holdCounter_ >= holdSamples)
        {
            holdCounter_ = 0;
            heldSample_ = crushed;
        }

        return heldSample_;
    }

private:
    static float quantize (float x, float crushNorm) noexcept
    {
        crushNorm = std::clamp (crushNorm, 0.0f, 1.0f);
        const float steps = 2.0f + (1.0f - crushNorm) * 254.0f;
        return std::round (x * steps) / steps;
    }

    double sampleRate_ = 44100.0;
    int holdCounter_ = 0;
    float heldSample_ = 0.0f;
    TwoTimesNonlinear saturate2x_;
};

} // namespace wave909::dsp
