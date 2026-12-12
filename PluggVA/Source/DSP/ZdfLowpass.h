#pragma once

#include <algorithm>
#include <cmath>

namespace pluggva::dsp
{

class ZdfLowpass final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        cutoffSlewCoeff_ = 1.0f - std::exp (-1.0f / (0.0035f * static_cast<float> (sampleRate_)));
    }

    void reset() noexcept
    {
        ic1eq_ = 0.0f;
        ic2eq_ = 0.0f;
        cutoffState_ = 0.68f;
        resonanceState_ = 0.22f;
    }

    void setCoefficientSlew (bool enabled) noexcept
    {
        coefficientSlew_ = enabled;
    }

    float process (float input, float cutoffNorm, float resonanceNorm) noexcept
    {
        cutoffNorm = std::clamp (cutoffNorm, 0.0f, 1.0f);
        resonanceNorm = std::clamp (resonanceNorm, 0.0f, 1.0f);

        if (coefficientSlew_)
        {
            cutoffState_ += (cutoffNorm - cutoffState_) * cutoffSlewCoeff_;
            resonanceState_ += (resonanceNorm - resonanceState_) * cutoffSlewCoeff_;
        }
        else
        {
            cutoffState_ = cutoffNorm;
            resonanceState_ = resonanceNorm;
        }

        const float fcHz = 20.0f + std::pow (cutoffState_, 2.2f) * 19800.0f;
        const float g = std::tan (3.14159265f * fcHz / static_cast<float> (sampleRate_));
        const float k = 0.25f + resonanceState_ * 2.75f;

        const float limitedFeedback = std::tanh (ic2eq_ * (1.0f + resonanceState_ * 5.0f));
        const float x = input - limitedFeedback * (resonanceState_ * 1.25f);

        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float v3 = x - ic2eq_;
        const float v1 = a1 * ic1eq_ + a2 * v3;
        const float v2 = ic2eq_ + a2 * ic1eq_ + a3 * v3;

        ic1eq_ = 2.0f * v1 - ic1eq_;
        ic2eq_ = 2.0f * v2 - ic2eq_;

        return v2;
    }

private:
    double sampleRate_ = 44100.0;
    float ic1eq_ = 0.0f;
    float ic2eq_ = 0.0f;
    float cutoffState_ = 0.68f;
    float resonanceState_ = 0.22f;
    float cutoffSlewCoeff_ = 0.02f;
    bool coefficientSlew_ = true;
};

} // namespace pluggva::dsp