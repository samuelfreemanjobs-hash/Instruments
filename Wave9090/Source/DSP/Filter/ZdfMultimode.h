#pragma once

#include "DSP/DspUtils.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>

namespace wave9090::dsp
{

/** Trapezoidal SVF — LP / BP / HP at 12 or 24 dB (cascade). Resonance soft-limits integrator feedback. */
class ZdfMultimode final
{
public:
    enum class Mode : std::uint8_t
    {
        lowPass12 = 0,
        lowPass24,
        bandPass12,
        bandPass24,
        highPass12,
        highPass24,
    };

    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        constexpr float kCoeffSmoothMs = 3.5f;
        constexpr float kCoeffOpenMs = 0.65f;
        coeffSmooth_ = 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate_) * kCoeffSmoothMs * 0.001f));
        coeffOpen_ = 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate_) * kCoeffOpenMs * 0.001f));
    }

    void snapTo (float cutoffNorm, float resonanceNorm) noexcept
    {
        cutoffNorm = std::clamp (cutoffNorm, 0.0f, 1.0f);
        resonanceNorm = std::clamp (resonanceNorm, 0.0f, 1.0f);
        const float fcHz = 20.0f + std::pow (cutoffNorm, 2.2f) * 19800.0f;
        gSmooth_ = std::tan (3.14159265f * fcHz / static_cast<float> (sampleRate_));
        const float k = 0.5f + resonanceNorm * 1.85f;
        rSmooth_ = 1.0f / std::max (0.08f, k);
    }

    void resetIntegrators() noexcept
    {
        ic1eq_ = ic2eq_ = 0.0f;
        ic1eqB_ = ic2eqB_ = 0.0f;
    }

    void reset() noexcept
    {
        resetIntegrators();
        gSmooth_ = 0.0f;
        rSmooth_ = 1.0f;
    }

    void setMode (Mode m) noexcept { mode_ = m; }

    static float measureResonancePeakGainDb (double sampleRate) noexcept
    {
        ZdfMultimode filter;
        filter.prepare (sampleRate);
        filter.setMode (Mode::lowPass24);
        constexpr float kCutoffNorm = 0.42f;
        constexpr float kResNorm = 0.92f;
        const float fcHz = 20.0f + std::pow (kCutoffNorm, 2.2f) * 19800.0f;
        constexpr float kInAmp = 0.18f;
        const int n = static_cast<int> (sampleRate * 2.0);
        double phase = 0.0;
        float peak = 0.0f;
        const double phaseInc = 2.0 * 3.141592653589793 * static_cast<double> (fcHz) / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            const float x = kInAmp * static_cast<float> (std::sin (phase));
            phase += phaseInc;
            peak = std::max (peak, std::abs (filter.process (x, kCutoffNorm, kResNorm)));
        }
        return static_cast<float> (20.0 * std::log10 (static_cast<double> (peak) / static_cast<double> (kInAmp) + 1.0e-12));
    }

    static float measureSelfOscIdlePeakDb (double sampleRate) noexcept
    {
        ZdfMultimode filter;
        filter.prepare (sampleRate);
        filter.setMode (Mode::lowPass24);
        constexpr float kCutoffNorm = 0.38f;
        constexpr float kResNorm = 0.94f;
        filter.snapTo (kCutoffNorm, kResNorm);
        float peak = 0.0f;
        const int n = static_cast<int> (sampleRate * 1.5);
        for (int i = 0; i < n; ++i)
        {
            const float y = filter.process (0.0f, kCutoffNorm, kResNorm);
            if (i > n / 3)
                peak = std::max (peak, std::abs (y));
        }
        return 20.0f * std::log10 (static_cast<double> (peak) + 1.0e-12);
    }

    float process (float input, float cutoffNorm, float resonanceNorm) noexcept
    {
        cutoffNorm = std::clamp (cutoffNorm, 0.0f, 1.0f);
        resonanceNorm = std::clamp (resonanceNorm, 0.0f, 1.0f);

        const float fcHz = 20.0f + std::pow (cutoffNorm, 2.2f) * 19800.0f;
        const float gTarget = std::tan (3.14159265f * fcHz / static_cast<float> (sampleRate_));
        const float k = 0.5f + resonanceNorm * 1.85f;
        const float rTarget = 1.0f / std::max (0.08f, k);
        const float coeff = (gTarget > gSmooth_) ? coeffOpen_ : coeffSmooth_;
        gSmooth_ += (gTarget - gSmooth_) * coeff;
        rSmooth_ += (rTarget - rSmooth_) * coeff;
        const float g = gSmooth_;
        const float R = rSmooth_;
        const float resFromSlew = std::clamp ((1.0f / std::max (R, 0.08f) - 0.5f) / 1.85f, 0.0f, 1.0f);
        const float resClamped = std::min (resFromSlew, 0.96f);
        constexpr float kResKnee = 0.28f;
        const float kneeT = std::clamp ((resClamped - kResKnee) / (1.0f - kResKnee), 0.0f, 1.0f);
        const float kneeRamp = kneeT * kneeT * (3.0f - 2.0f * kneeT);
        const float resBlend = resClamped * resClamped * 0.58f * kneeRamp;

        const float resDriveNorm = resFromSlew;
        const auto feedbackState = [resBlend] (float ic2eq, float resDrive) noexcept
        {
            if (resBlend < 1.0e-7f)
                return ic2eq;
            const float drive = 1.0f + resDrive * 3.6f;
            const float div = std::max (drive, 0.75f);
            const float saturated = std::tanh (ic2eq * drive) / div;
            return ic2eq + resBlend * (saturated - ic2eq);
        };

        const auto stage = [&] (float x, float& ic1eq, float& ic2eq, bool saturate) -> std::tuple<float, float, float>
        {
            const float fb = saturate ? feedbackState (ic2eq, resDriveNorm) : ic2eq;
            const float v3 = x - fb;
            const float a1 = 1.0f / (1.0f + g * (g + R));
            const float a2 = g * a1;
            const float a3 = g * a2;
            const float v1 = a1 * ic1eq + a2 * v3;
            const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
            ic1eq = 2.0f * v1 - ic1eq;
            ic2eq = 2.0f * v2 - ic2eq;
            const float lp = v2;
            const float bp = g * v1;
            const float hp = x - k * bp - lp;
            return { lp, bp, hp };
        };

        const float x = flushDenormal (input);
        auto [lp1, bp1, hp1] = stage (x, ic1eq_, ic2eq_, true);

        const bool use24 = (mode_ == Mode::lowPass24 || mode_ == Mode::bandPass24 || mode_ == Mode::highPass24);
        float lp = lp1;
        float bp = bp1;
        float hp = hp1;
        if (use24)
        {
            auto [lp2, bp2, hp2] = stage (lp1, ic1eqB_, ic2eqB_, false);
            lp = lp2;
            bp = 0.5f * (bp1 + bp2);
            hp = hp2;
        }

        switch (mode_)
        {
            case Mode::lowPass12:
            case Mode::lowPass24:
                return lp;
            case Mode::bandPass12:
            case Mode::bandPass24:
                return bp;
            case Mode::highPass12:
            case Mode::highPass24:
                return hp;
        }
        return lp;
    }

private:
    double sampleRate_ = 44100.0;
    Mode mode_ = Mode::lowPass24;
    float ic1eq_ = 0.0f;
    float ic2eq_ = 0.0f;
    float ic1eqB_ = 0.0f;
    float ic2eqB_ = 0.0f;
    float gSmooth_ = 0.0f;
    float rSmooth_ = 1.0f;
    float coeffSmooth_ = 0.05f;
    float coeffOpen_ = 0.25f;
};

} // namespace wave9090::dsp