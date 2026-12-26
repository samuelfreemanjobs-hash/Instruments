#pragma once

namespace wave909::dsp
{

/** Lightweight 2x internal-rate wrapper for per-sample nonlinearities (no heap). */
class TwoTimesNonlinear final
{
public:
    void reset() noexcept { prevInput_ = 0.0f; }

    template <typename Fn>
    float process (float input, Fn&& fn) noexcept
    {
        const float mid = 0.5f * (input + prevInput_);
        prevInput_ = input;
        const float y0 = fn (input);
        const float y1 = fn (mid);
        return 0.5f * (y0 + y1);
    }

private:
    float prevInput_ = 0.0f;
};

} // namespace wave909::dsp