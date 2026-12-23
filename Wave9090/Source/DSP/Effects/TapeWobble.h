#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wave9090::dsp
{

/** Macro: wow/flutter pitch drift, pink wander, filter breathe, tape saturation + hiss. */
class TapeWobble final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        macroCoef_ = 1.0f - std::exp (-1.0f / (0.022f * static_cast<float> (sampleRate_)));
        wanderLpCoef_ = 1.0f - std::exp (-2.0f * 3.14159265f * 0.28f / static_cast<float> (sampleRate_));
        wanderFastLpCoef_ = 1.0f - std::exp (-2.0f * 3.14159265f * 2.4f / static_cast<float> (sampleRate_));
        rateModLpCoef_ = 1.0f - std::exp (-2.0f * 3.14159265f * 2.2f / static_cast<float> (sampleRate_));
        cutDriftLpCoef_ = 1.0f - std::exp (-2.0f * 3.14159265f * 0.08f / static_cast<float> (sampleRate_));
    }

    void reset() noexcept
    {
        wowPhase_ = 0.0;
        flutterPhase_ = 0.0;
        hfState_ = 0.0f;
        wanderLp_ = 0.0f;
        wanderFastLp_ = 0.0f;
        rateModLp_ = 0.0f;
        cutDriftLp_ = 0.0f;
        cachedPitchMul_ = 1.0f;
        cachedCutoffOffset_ = 0.0f;
        sampleTicked_ = false;
        rng_ = 1u;
    }

    void seed (std::uint32_t voiceRng) noexcept
    {
        rng_ = voiceRng != 0u ? voiceRng : 1u;
        wowPhase_ = nextPhaseSeed();
        flutterPhase_ = nextPhaseSeed();
        wanderLp_ = 0.0f;
        wanderFastLp_ = 0.0f;
        rateModLp_ = 0.0f;
        cutDriftLp_ = 0.0f;
    }

    void setMacro (float macro01) noexcept
    {
        macroTarget_ = std::clamp (macro01, 0.0f, 1.0f);
    }

    /** Call once at the start of each audio sample (before pitchMultiplier / processTape). */
    void tickSample() noexcept
    {
        if (sampleTicked_)
            return;
        sampleTicked_ = true;

        macroSmoothed_ += (macroTarget_ - macroSmoothed_) * macroCoef_;
        const float macro = macroSmoothed_;

        const float white = nextWhite();
        rateModLp_ += rateModLpCoef_ * (white - rateModLp_);
        wanderLp_ += wanderLpCoef_ * (white - wanderLp_);
        wanderFastLp_ += wanderFastLpCoef_ * (white - wanderFastLp_);
        cutDriftLp_ += cutDriftLpCoef_ * (white - cutDriftLp_);

        const double wowHz = (0.15 + static_cast<double> (macro) * 0.55) * (1.0 + static_cast<double> (rateModLp_) * 0.32);
        const double flutterHz = (3.6 + static_cast<double> (macro) * 9.5) * (1.0 + static_cast<double> (rateModLp_) * 0.08);

        wowPhase_ += juceTwoPi * wowHz / sampleRate_;
        flutterPhase_ += juceTwoPi * flutterHz / sampleRate_;
        if (wowPhase_ > juceTwoPi)
            wowPhase_ -= juceTwoPi;
        if (flutterPhase_ > juceTwoPi)
            flutterPhase_ -= juceTwoPi;

        const float wow = std::sin (static_cast<float> (wowPhase_)) * macro * 0.0132f;
        const float flutter = std::sin (static_cast<float> (flutterPhase_)) * macro * 0.0048f;
        const float wander = wanderLp_ * macro * 0.031f + wanderFastLp_ * macro * 0.024f;
        cachedPitchMul_ = 1.0f + wow + flutter + wander;
        cachedCutoffOffset_ = cutDriftLp_ * macro * 0.048f;
    }

    float pitchMultiplier() noexcept { return cachedPitchMul_; }

    float filterCutoffOffset() const noexcept
    {
        return cachedCutoffOffset_;
    }

    float subDetuneCents() const noexcept
    {
        return macroSmoothed_ * 18.0f + wanderLp_ * macroSmoothed_ * 4.5f;
    }

    float noiseGain (float velocity) const noexcept
    {
        return macroSmoothed_ * macroSmoothed_ * 0.08f * velocity;
    }

    float processTape (float input) noexcept
    {
        const float macro = macroSmoothed_;
        const float sat = std::tanh (input * (1.0f + macro * 1.5f));
        const float hfLoss = 4000.0f + (1.0f - macro) * 14000.0f;
        const float a = std::exp (-2.0f * 3.14159265f * hfLoss / static_cast<float> (sampleRate_));
        hfState_ = a * hfState_ + (1.0f - a) * sat;
        return hfState_;
    }

    float nextNoiseSample (std::uint32_t& voiceRng) noexcept
    {
        voiceRng = voiceRng * 1664525u + 1013904223u;
        const float u = static_cast<float> (voiceRng & 0xffff) / 65535.0f;
        return (u * 2.0f - 1.0f) * noiseGain (1.0f);
    }

    void endSample() noexcept
    {
        sampleTicked_ = false;
    }

private:
    float nextWhite() noexcept
    {
        rng_ = rng_ * 1664525u + 1013904223u;
        const float u = static_cast<float> (rng_ & 0xffff) / 65535.0f;
        return u * 2.0f - 1.0f;
    }

    double nextPhaseSeed() noexcept
    {
        rng_ = rng_ * 1664525u + 1013904223u;
        const float u = static_cast<float> (rng_ & 0xffff) / 65535.0f;
        return static_cast<double> (u) * juceTwoPi;
    }

    static constexpr double juceTwoPi = 6.283185307179586;

    double sampleRate_ = 44100.0;
    double wowPhase_ = 0.0;
    double flutterPhase_ = 0.0;
    float macroTarget_ = 0.0f;
    float macroSmoothed_ = 0.0f;
    float macroCoef_ = 0.001f;
    float wanderLp_ = 0.0f;
    float wanderLpCoef_ = 0.001f;
    float wanderFastLp_ = 0.0f;
    float wanderFastLpCoef_ = 0.001f;
    float rateModLp_ = 0.0f;
    float rateModLpCoef_ = 0.001f;
    float cutDriftLp_ = 0.0f;
    float cutDriftLpCoef_ = 0.001f;
    float cachedPitchMul_ = 1.0f;
    float cachedCutoffOffset_ = 0.0f;
    bool sampleTicked_ = false;
    std::uint32_t rng_ = 1u;
    float hfState_ = 0.0f;
};

} // namespace wave9090::dsp