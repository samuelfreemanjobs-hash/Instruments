#pragma once

namespace wave9090::test::pr202
{

/** Pre-pass-4 2x OS (linear midpoint / box average). */
class Oversampler2x final
{
public:
    template <typename ProcFn>
    float process (float input, ProcFn&& fn) noexcept
    {
        const float mid = 0.5f * (lastInput_ + input);
        lastInput_ = input;
        const float y0 = fn (mid);
        const float y1 = fn (input);
        return 0.5f * (y0 + y1);
    }

    void reset() noexcept { lastInput_ = 0.0f; }

private:
    float lastInput_ = 0.0f;
};

} // namespace wave9090::test::pr202