#pragma once

/** Pre–elite-pass-5 tape macro (dual sine only, no wander, shared phase per voice). */
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wave9090::test::legacy
{

class TapeWobble final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    }

    void reset() noexcept
    {
        wowPhase_ = 0.0;
        flutterPhase_ = 0.0;
        hfState_ = 0.0f;
    }

    void seed (std::uint32_t) noexcept {}

    void endSample() noexcept {}

    void setMacro (float macro01) noexcept
    {
        macro_ = std::clamp (macro01, 0.0f, 1.0f);
    }

    void tickSample() noexcept
    {
        advancePhases();
    }

    float pitchMultiplier() noexcept
    {
        const float wow = std::sin (static_cast<float> (wowPhase_)) * macro_ * 0.012f;
        const float flutter = std::sin (static_cast<float> (flutterPhase_)) * macro_ * 0.004f;
        return 1.0f + wow + flutter;
    }

    float filterCutoffOffset() const noexcept { return 0.0f; }

    float subDetuneCents() const noexcept
    {
        return macro_ * 18.0f;
    }

    float noiseGain (float velocity) const noexcept
    {
        return macro_ * macro_ * 0.08f * velocity;
    }

    float processTape (float input) noexcept
    {
        const float sat = std::tanh (input * (1.0f + macro_ * 1.5f));
        const float hfLoss = 4000.0f + (1.0f - macro_) * 14000.0f;
        const float a = std::exp (-2.0f * 3.14159265f * hfLoss / static_cast<float> (sampleRate_));
        hfState_ = a * hfState_ + (1.0f - a) * sat;
        return hfState_;
    }

    float nextNoiseSample (std::uint32_t& rng) noexcept
    {
        rng = rng * 1664525u + 1013904223u;
        const float u = static_cast<float> (rng & 0xffff) / 65535.0f;
        return (u * 2.0f - 1.0f) * noiseGain (1.0f);
    }

private:
    void advancePhases() noexcept
    {
        const double wowHz = 0.15 + static_cast<double> (macro_) * 0.55;
        const double flutterHz = 4.0 + static_cast<double> (macro_) * 9.0;
        wowPhase_ += juceTwoPi * wowHz / sampleRate_;
        flutterPhase_ += juceTwoPi * flutterHz / sampleRate_;
        if (wowPhase_ > juceTwoPi)
            wowPhase_ -= juceTwoPi;
        if (flutterPhase_ > juceTwoPi)
            flutterPhase_ -= juceTwoPi;
    }

    static constexpr double juceTwoPi = 6.283185307179586;

    double sampleRate_ = 44100.0;
    double wowPhase_ = 0.0;
    double flutterPhase_ = 0.0;
    float macro_ = 0.0f;
    float hfState_ = 0.0f;
};

} // namespace wave9090::test::legacy