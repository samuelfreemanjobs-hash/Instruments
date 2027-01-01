#pragma once

#include "Engine/SynthParams.h"

#include <algorithm>
#include <cmath>

namespace pluggva::dsp
{

class PolyBlepOscillator final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    }

    void reset() noexcept
    {
        phase_ = 0.0;
        integrator_ = 0.0;
    }

    void setFrequency (float hz) noexcept
    {
        hz = std::clamp (hz, 0.0f, static_cast<float> (sampleRate_ * 0.45));
        phaseInc_ = hz / static_cast<float> (sampleRate_);
    }

    /** Soft boost toward 2× polyBLEP when stacking detuned unison voices (0–0.55). */
    void setUnisonOversampleBias (float bias) noexcept
    {
        unisonOversampleBias_ = std::clamp (bias, 0.0f, 0.55f);
    }

    /** Pass #5 square path (2× polyBLEP only) for offline before/after. */
    void setPass5SquareUnisonBaselineForMeasurement (bool enabled) noexcept
    {
        pass5SquareUnisonBaseline_ = enabled;
    }

    /** PR #224 / pass #4 baseline: single-rate polyBLEP only. */
    float pass4Process (Waveform wave, float pulseWidth) noexcept
    {
        return processSingleStep (wave, pulseWidth);
    }

    /** Production: pitch-aware band-limiting (Fourier saw / 2× polyBLEP for other shapes). */
    float process (Waveform wave, float pulseWidth) noexcept
    {
        const float blend = oversampleBlendAmount (wave);
        if (blend <= 1.0e-5f)
            return processSingleStep (wave, pulseWidth);

        const auto bandlimitedStep = [&]() -> float
        {
            if (wave == Waveform::saw)
                return processBandlimitedSaw();
            if (wave == Waveform::square)
            {
                if (pass5SquareUnisonBaseline_)
                    return processOversampledN (wave, pulseWidth, 2);
                return processBandlimitedSquare();
            }
            return processOversampledN (wave, pulseWidth, 2);
        };

        if (blend >= 1.0f - 1.0e-5f)
            return bandlimitedStep();

        const double savedPhase = phase_;
        const float savedIntegrator = integrator_;
        const float single = processSingleStep (wave, pulseWidth);
        phase_ = savedPhase;
        integrator_ = savedIntegrator;
        const float limited = bandlimitedStep();
        return single * (1.0f - blend) + limited * blend;
    }

private:
    static bool isDiscontinuous (Waveform wave) noexcept
    {
        return wave == Waveform::saw || wave == Waveform::square || wave == Waveform::pulse;
    }

    float oversampleBlendAmount (Waveform wave) const noexcept
    {
        if (! isDiscontinuous (wave))
        {
            const float pitchInc = phaseInc_;
            constexpr float kLoTri = 0.018f;
            constexpr float kHiTri = 0.055f;
            if (pitchInc <= kLoTri)
                return 0.0f;
            if (pitchInc >= kHiTri)
                return 1.0f;
            const float t = (pitchInc - kLoTri) / (kHiTri - kLoTri);
            return t * t * (3.0f - 2.0f * t);
        }

        const float pitchInc = phaseInc_ + unisonOversampleBias_ * 0.0045f;
        constexpr float kLo = 0.0018f;
        constexpr float kHi = 0.0115f;
        if (pitchInc <= kLo)
            return 0.0f;
        if (pitchInc >= kHi)
            return 1.0f;
        const float t = (pitchInc - kLo) / (kHi - kLo);
        return t * t * (3.0f - 2.0f * t);
    }

    float processBandlimitedSaw() noexcept
    {
        const double f0 = std::max (1.0, phaseInc_ * sampleRate_);
        const int hNyquist = static_cast<int> (std::floor (0.45 * sampleRate_ / f0));
        const int hMax = std::clamp (hNyquist, 1, 96);
        const double angle = phase_ * 6.283185307179586;
        const double sa = std::sin (angle);
        const double ca = std::cos (angle);
        double sum = sa;
        double sh = sa;
        double ch = ca;
        for (int h = 2; h <= hMax; ++h)
        {
            const double nsh = sh * ca + ch * sa;
            const double nch = ch * ca - sh * sa;
            sh = nsh;
            ch = nch;
            sum += sh / static_cast<double> (h);
        }

        phase_ += phaseInc_;
        if (phase_ >= 1.0)
            phase_ -= 1.0;

        // Same rising-saw polarity as processSingleStep (2t - 1), not inverted Fourier convention.
        return -static_cast<float> (sum * (2.0 / 3.141592653589793));
    }

    /** Odd-harmonic Fourier series; matches polyBLEP square polarity (±1). */
    float processBandlimitedSquare() noexcept
    {
        const double f0 = std::max (1.0, phaseInc_ * sampleRate_);
        const int hNyquist = static_cast<int> (std::floor (0.45 * sampleRate_ / f0));
        const int hMax = std::clamp (hNyquist, 1, 96);
        const double angle = phase_ * 6.283185307179586;
        const double sa = std::sin (angle);
        const double ca = std::cos (angle);
        const double sin2a = 2.0 * sa * ca;
        const double cos2a = ca * ca - sa * sa;

        double sum = sa;
        double sh = sa;
        double ch = ca;
        for (int h = 3; h <= hMax; h += 2)
        {
            const double nsh = sh * cos2a + ch * sin2a;
            const double nch = ch * cos2a - sh * sin2a;
            sh = nsh;
            ch = nch;
            sum += sh / static_cast<double> (h);
        }

        phase_ += phaseInc_;
        if (phase_ >= 1.0)
            phase_ -= 1.0;

        return static_cast<float> ((4.0 / 3.141592653589793) * sum);
    }

    float processOversampledN (Waveform wave, float pulseWidth, int factor) noexcept
    {
        const float savedInc = phaseInc_;
        phaseInc_ = savedInc / static_cast<float> (factor);
        float acc = 0.0f;
        for (int k = 0; k < factor; ++k)
            acc += processSingleStep (wave, pulseWidth);
        phaseInc_ = savedInc;
        return acc / static_cast<float> (factor);
    }

    float processSingleStep (Waveform wave, float pulseWidth) noexcept
    {
        pulseWidth = std::clamp (pulseWidth, 0.05f, 0.95f);
        const float t = static_cast<float> (phase_);
        const float dt = phaseInc_;

        float out = 0.0f;
        switch (wave)
        {
            case Waveform::saw:
                out = 2.0f * t - 1.0f - polyBlep (t, dt);
                break;
            case Waveform::square:
            {
                out = t < 0.5f ? 1.0f : -1.0f;
                out += polyBlep (t, dt);
                out -= polyBlep (std::fmod (t + 0.5f, 1.0f), dt);
                break;
            }
            case Waveform::pulse:
            {
                out = t < pulseWidth ? 1.0f : -1.0f;
                out += polyBlep (t, dt);
                const float t2 = std::fmod (t + (1.0f - pulseWidth), 1.0f);
                out -= polyBlep (t2, dt);
                break;
            }
            case Waveform::triangle:
            {
                const float sq = t < 0.5f ? 1.0f : -1.0f;
                const float blep = polyBlep (t, dt) - polyBlep (std::fmod (t + 0.5f, 1.0f), dt);
                integrator_ += (sq + blep) * dt * 4.0f;
                integrator_ = std::clamp (integrator_, -1.0f, 1.0f);
                out = integrator_;
                break;
            }
        }

        phase_ += phaseInc_;
        if (phase_ >= 1.0)
            phase_ -= 1.0;

        return out;
    }

    static float polyBlep (float t, float dt) noexcept
    {
        if (dt <= 0.0f)
            return 0.0f;

        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }

        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }

        return 0.0f;
    }

    double sampleRate_ = 44100.0;
    double phase_ = 0.0;
    float phaseInc_ = 0.0f;
    float integrator_ = 0.0f;
    float unisonOversampleBias_ = 0.0f;
    bool pass5SquareUnisonBaseline_ = false;
};

} // namespace pluggva::dsp