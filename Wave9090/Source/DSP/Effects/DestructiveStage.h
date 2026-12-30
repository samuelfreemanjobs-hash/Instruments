#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace wave9090::dsp
{

/** Drive + bitcrush + sample-hold decimator (destructive circuit). Hold edges are dezipped. */
class DestructiveStage final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        preCrushBaseHz_ = 11500.0f;
        dezipLen_ = std::max (6, static_cast<int> (sampleRate_ * 0.00028));
    }

    void reset() noexcept
    {
        holdCounter_ = 0;
        heldOut_ = 0.0f;
        preCrushState_ = 0.0f;
        dezipRemain_ = 0;
        dezipFrom_ = 0.0f;
        dezipTo_ = 0.0f;
        initialized_ = false;
        holdDezipEnabled_ = false;
    }

    float process (float input, float driveNorm, float crushNorm, bool destructive) noexcept
    {
        if (! destructive)
            return std::tanh (input * (1.0f + driveNorm * 0.5f));

        crushNorm = std::clamp (crushNorm, 0.0f, 1.0f);
        const float driven = std::tanh (input * (1.0f + driveNorm * 8.0f));
        float quantIn = driven;
        if (crushNorm > 0.42f)
        {
            const float crushLpHz = preCrushBaseHz_ - crushNorm * 7800.0f;
            const float preCoef = std::exp (-2.0f * 3.14159265f * crushLpHz / static_cast<float> (sampleRate_));
            preCrushState_ = preCoef * preCrushState_ + (1.0f - preCoef) * driven;
            quantIn = preCrushState_;
        }
        const float crushed = quantize (quantIn, crushNorm);

        if (! initialized_)
        {
            heldOut_ = crushed;
            initialized_ = true;
        }

        const int holdSamples = 1 + static_cast<int> (crushNorm * 24.0f);
        const bool useHoldDezip = holdSamples > 1 && dezipLen_ > 1;

        if (useHoldDezip != holdDezipEnabled_)
        {
            holdDezipEnabled_ = useHoldDezip;
            dezipRemain_ = 0;
            heldOut_ = crushed;
        }

        if (++holdCounter_ >= holdSamples)
        {
            holdCounter_ = 0;
            if (useHoldDezip)
                beginDezip (crushed);
            else
                heldOut_ = crushed;
        }

        if (useHoldDezip)
            advanceDezip();

        return heldOut_;
    }

private:
    static float quantize (float x, float crushNorm) noexcept
    {
        crushNorm = std::clamp (crushNorm, 0.0f, 1.0f);
        const float steps = 2.0f + (1.0f - crushNorm) * 254.0f;
        return std::round (x * steps) / steps;
    }

    void beginDezip (float crushed) noexcept
    {
        if (dezipLen_ <= 1)
        {
            heldOut_ = crushed;
            dezipRemain_ = 0;
            return;
        }
        dezipFrom_ = heldOut_;
        dezipTo_ = crushed;
        dezipRemain_ = dezipLen_;
    }

    void advanceDezip() noexcept
    {
        if (dezipRemain_ <= 0)
            return;

        --dezipRemain_;
        const float denom = static_cast<float> (std::max (dezipLen_ - 1, 1));
        const float t = 1.0f - static_cast<float> (dezipRemain_) / denom;
        const float s = t * t * (3.0f - 2.0f * t);
        heldOut_ = dezipFrom_ + (dezipTo_ - dezipFrom_) * s;
        if (dezipRemain_ == 0)
            heldOut_ = dezipTo_;
    }

    double sampleRate_ = 44100.0;
    int holdCounter_ = 0;
    int dezipLen_ = 8;
    int dezipRemain_ = 0;
    float heldOut_ = 0.0f;
    float dezipFrom_ = 0.0f;
    float dezipTo_ = 0.0f;
    float preCrushState_ = 0.0f;
    float preCrushBaseHz_ = 11500.0f;
    bool initialized_ = false;
    bool holdDezipEnabled_ = false;
};

} // namespace wave9090::dsp