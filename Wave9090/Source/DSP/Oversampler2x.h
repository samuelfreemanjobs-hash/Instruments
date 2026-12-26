#pragma once

#include "DSP/DspUtils.h"

#include <algorithm>
#include <cmath>

namespace wave9090::dsp
{

/** 2x oversampling with midpoint nonlinear evaluation and one-pole decimation LP (~0.44 fs). */
class Oversampler2x final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        const float fc = 0.38f * static_cast<float> (sampleRate_);
        decimateCoef_ = std::exp (-2.0f * 3.14159265f * fc / static_cast<float> (2.0 * sampleRate_));
    }

    template <typename ProcFn>
    float process (float input, ProcFn&& fn) noexcept
    {
        const float mid = 0.5f * (lastInput_ + input);
        lastInput_ = input;
        const float y0 = fn (mid);
        const float y1 = fn (input);
        const float halfRate = 0.5f * (y0 + y1);
        decimateLp_ = decimateCoef_ * decimateLp_ + (1.0f - decimateCoef_) * halfRate;
        return flushDenormal (decimateLp_);
    }

    void reset() noexcept
    {
        lastInput_ = 0.0f;
        decimateLp_ = 0.0f;
    }

private:
    double sampleRate_ = 44100.0;
    float lastInput_ = 0.0f;
    float decimateLp_ = 0.0f;
    float decimateCoef_ = 0.5f;
};

} // namespace wave9090::dsp