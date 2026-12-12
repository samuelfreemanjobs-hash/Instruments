#pragma once

#include <algorithm>
#include <cmath>

namespace pluggva::dsp
{

/** 2× oversampled tanh drive — RT-safe, no heap. */
class OversampledDrive final
{
public:
    void reset() noexcept
    {
        hold_ = 0.0f;
    }

    float process (float input, float driveNorm) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        if (driveNorm <= 0.0f)
            return input;

        const float driveGain = 1.0f + driveNorm * 6.0f;
        const float norm = 1.0f / std::tanh (driveGain);

        const float up0 = input;
        const float up1 = 0.5f * (input + hold_);
        hold_ = input;

        const auto shape = [&] (float x) noexcept {
            return std::tanh (x * driveGain) * norm;
        };

        return 0.5f * (shape (up0) + shape (up1));
    }

    static float legacyProcess (float input, float driveNorm) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        if (driveNorm <= 0.0f)
            return input;

        const float driveGain = 1.0f + driveNorm * 6.0f;
        return std::tanh (input * driveGain) / std::tanh (driveGain);
    }

private:
    float hold_ = 0.0f;
};

} // namespace pluggva::dsp