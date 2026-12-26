#pragma once

#include <algorithm>
#include <cmath>

namespace moogvoyager
{
/** Unity-normalized tanh soft clip; continuous for all drive > 0. */
inline float applyMixerSaturation(float sample, float drive) noexcept
{
    const float d = std::max(1.0e-5f, drive);
    const float td = std::tanh(d);
    if (td <= 1.0e-8f)
        return sample;
    return std::tanh(sample * d) / td;
}
} // namespace moogvoyager