#pragma once

#include <algorithm>
#include <cmath>

namespace moogvoyager
{
namespace detail
{
constexpr float kTwoPi = 6.283185307179586f;
constexpr float kPi = 3.141592653589793f;

inline float polyBlep(float phase, float dt) noexcept
{
    if (dt <= 0.0f)
        return 0.0f;
    if (phase < dt)
    {
        const float t = phase / dt;
        return t + t - t * t - 1.0f;
    }
    if (phase > 1.0f - dt)
    {
        const float t = (phase - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
} // namespace detail

/** Rising saw: Fourier partials for mids/highs; PolyBLEP when partial count would dominate CPU. */
inline float bandLimitedSaw(float phase01, float fundamentalHz, float sampleRate) noexcept
{
    const float f0 = std::max(16.0f, fundamentalHz);
    const int maxHarmonic =
        std::max(1, std::min(127, static_cast<int>(0.41f * sampleRate / f0)));
    constexpr int kFourierHarmonicCap = 48;
    if (maxHarmonic > kFourierHarmonicCap)
    {
        const float dt = std::min(0.5f, f0 / sampleRate);
        return (2.0f * phase01 - 1.0f) - detail::polyBlep(phase01, dt);
    }
    const float x = phase01 * detail::kTwoPi;
    float sum = 0.0f;
    for (int k = 1; k <= maxHarmonic; ++k)
        sum += std::sin(static_cast<float>(k) * x) / static_cast<float>(k);
    constexpr float kNorm = -2.0f / detail::kPi;
    return std::clamp(sum * kNorm, -1.05f, 1.05f);
}

/** Odd-harmonic triangle (Fourier) — alias-free when harmonic count respects Nyquist. */
inline float bandLimitedTriangle(float phase01, float fundamentalHz, float sampleRate) noexcept
{
    const float f0 = std::max(16.0f, fundamentalHz);
    const int maxHarmonic =
        std::max(1, std::min(63, static_cast<int>(0.41f * sampleRate / f0)));
    const float x = phase01 * detail::kTwoPi;
    float sum = 0.0f;
    for (int k = 1; k <= maxHarmonic; k += 2)
    {
        const float sign = ((k - 1) / 2) % 2 == 0 ? 1.0f : -1.0f;
        const float kf = static_cast<float>(k);
        sum += sign * std::sin(kf * x) / (kf * kf);
    }
    constexpr float kNorm = 8.0f / (detail::kPi * detail::kPi);
    return std::clamp(sum * kNorm, -1.05f, 1.05f);
}

/** Odd-harmonic square (Gibbs rolloff) — alias-free for bass fundamentals. */
inline float bandLimitedOddSquare(float phase01, float fundamentalHz, float sampleRate) noexcept
{
    const float f0 = std::max(16.0f, fundamentalHz);
    const int maxHarmonic =
        std::max(1, std::min(31, static_cast<int>(0.41f * sampleRate / f0)));
    const float x = phase01 * detail::kTwoPi;
    float sum = 0.0f;
    for (int k = 1; k <= maxHarmonic; k += 2)
        sum += std::sin(static_cast<float>(k) * x) / static_cast<float>(k);
    return std::clamp(sum * (4.0f / detail::kPi), -1.05f, 1.05f);
}
} // namespace moogvoyager