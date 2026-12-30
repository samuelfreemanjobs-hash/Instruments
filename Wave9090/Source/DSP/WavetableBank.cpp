#include "DSP/WavetableBank.h"
#include "DSP/WavetableFft.h"

#include <algorithm>
#include <cmath>

namespace wave9090::dsp
{

WavetableBank::WavetableBank()
{
    legacyTables_ = std::make_unique<WavetableFrame[]> (kWavetableCount);
    mipLevels_.reserve (kMipLevels);
    for (std::size_t mip = 0; mip < kMipLevels; ++mip)
        mipLevels_.push_back (std::make_unique<WavetableFrame[]> (kWavetableCount));
}

void WavetableBank::rebuild() noexcept
{
    for (std::size_t w = 0; w < kWavetableCount; ++w)
    {
        WavetableFrame full{};
        buildFullCycle (w, full);
        removeDc (full);
        normalize (full);
        legacyTables_[w] = full;

        for (std::size_t mip = 0; mip < kMipLevels; ++mip)
        {
            const int maxHarm = std::max (1, static_cast<int> ((kWavetableSize / 2) >> mip) - static_cast<int> (kHarmSafetyBins));
            bandLimitCycle (full, maxHarm, mipLevels_[mip][w]);
            removeDc (mipLevels_[mip][w]);
            normalize (mipLevels_[mip][w]);
        }
    }
}

void WavetableBank::buildFullCycle (std::size_t waveIndex, WavetableFrame& out) noexcept
{
    if (waveIndex < kClassicWavetableCount)
        buildClassicWave (waveIndex, out);
    else
        buildTrapWave (waveIndex - kClassicWavetableCount, out);
}

int WavetableBank::harmonicsForWave (std::size_t waveIndex) noexcept
{
    const float t = static_cast<float> (waveIndex) / static_cast<float> (kClassicWavetableCount - 1);
    return static_cast<int> (2.0f + t * 46.0f);
}

void WavetableBank::buildClassicWave (std::size_t waveIndex, WavetableFrame& out) noexcept
{
    const float t = static_cast<float> (waveIndex) / static_cast<float> (kClassicWavetableCount - 1);
    const int maxHarm = harmonicsForWave (waveIndex);

    for (std::size_t i = 0; i < kWavetableSize; ++i)
    {
        const double phase = static_cast<double> (i) / static_cast<double> (kWavetableSize);
        double sum = 0.0;
        for (int h = 1; h <= maxHarm; ++h)
        {
            const double norm = 1.0 / static_cast<double> (h * h);
            const double phaseShift = static_cast<double> (waveIndex) * 0.11 * static_cast<double> (h);
            sum += norm * std::sin (juceTwoPi * phase * static_cast<double> (h) + phaseShift);
        }

        const double fm = std::sin (juceTwoPi * phase * (3.0 + t * 7.0)) * (0.08 + t * 0.25);
        const double grit = (waveIndex % 7 == 0) ? std::sin (juceTwoPi * phase * 13.0) * 0.15 : 0.0;
        out[i] = static_cast<float> (sum * (0.35 + t * 0.15) + fm + grit);
    }
}

void WavetableBank::buildTrapWave (std::size_t trapIndex, WavetableFrame& out) noexcept
{
    const int archetype = static_cast<int> (trapIndex % 10);
    const float variant = 0.08f + static_cast<float> (trapIndex / 10) * 0.15f;

    for (std::size_t i = 0; i < kWavetableSize; ++i)
    {
        const double phase = static_cast<double> (i) / static_cast<double> (kWavetableSize);
        double sample = 0.0;

        switch (archetype)
        {
            case 0:
                sample = std::sin (juceTwoPi * phase);
                sample += (0.14 + variant) * std::sin (juceTwoPi * phase * 2.0);
                sample += 0.05 * std::sin (juceTwoPi * phase * 3.0);
                break;
            case 1:
            {
                for (int h = 1; h <= 12; ++h)
                    sample += std::sin (juceTwoPi * phase * h) / static_cast<double> (h);
                sample *= 0.45 + variant;
                sample += std::sin (juceTwoPi * phase * 13.0) * (0.08 + variant * 0.2);
                break;
            }
            case 2:
                sample = (phase < 0.5) ? 1.0 : -1.0;
                sample += 0.35 * std::sin (juceTwoPi * phase * 3.0 + variant);
                break;
            case 3:
            {
                const double det = 1.0 + variant * 0.02;
                sample = std::sin (juceTwoPi * phase) + std::sin (juceTwoPi * phase * det);
                sample += 0.25 * std::sin (juceTwoPi * phase * 2.0);
                break;
            }
            case 4:
            {
                const double mod = std::sin (juceTwoPi * phase * (5.0 + variant * 8.0));
                sample = std::sin (juceTwoPi * phase * 3.0 + mod * (1.5 + variant));
                sample += 0.3 * std::sin (juceTwoPi * phase * 7.0);
                break;
            }
            case 5:
            {
                sample = std::sin (juceTwoPi * phase * (2.0 + variant));
                sample = std::tanh (sample * (2.5 + variant * 3.0));
                sample += std::sin (juceTwoPi * phase * 11.0) * 0.12;
                break;
            }
            case 6:
                sample = std::sin (juceTwoPi * phase);
                sample += 0.03 * std::sin (juceTwoPi * phase * 2.0);
                break;
            case 7:
                sample = std::sin (juceTwoPi * phase * 5.3) + std::sin (juceTwoPi * phase * 7.7);
                sample += std::sin (juceTwoPi * phase * 11.1) * (0.4 + variant);
                break;
            case 8:
            {
                for (int h = 1; h <= 20; ++h)
                    sample += std::sin (juceTwoPi * phase * h + variant) / static_cast<double> (h * h);
                sample *= 1.2 + variant;
                break;
            }
            default:
                sample = std::sin (juceTwoPi * phase + variant * std::sin (juceTwoPi * phase * 2.0));
                sample += 0.08 * std::sin (juceTwoPi * phase * 4.0);
                break;
        }

        out[i] = static_cast<float> (sample);
    }
}

void WavetableBank::removeDc (WavetableFrame& table) noexcept
{
    double mean = 0.0;
    for (float s : table)
        mean += static_cast<double> (s);
    mean /= static_cast<double> (kWavetableSize);
    for (float& s : table)
        s -= static_cast<float> (mean);
}

void WavetableBank::normalize (WavetableFrame& table) noexcept
{
    float peak = 0.0f;
    for (float s : table)
        peak = std::max (peak, std::abs (s));

    if (peak > 1.0e-6f)
    {
        const float g = 0.95f / peak;
        for (float& s : table)
            s *= g;
    }
}

float WavetableBank::mipBlend (double phaseInc) const noexcept
{
    phaseInc = std::clamp (phaseInc, 1.0e-9, 0.49);
    constexpr double kSafety = 0.42;
    const double mipFloat = std::log2 ((phaseInc * static_cast<double> (kWavetableSize)) / kSafety);
    return static_cast<float> (std::clamp (mipFloat, 0.0, static_cast<double> (kMipLevels - 1)));
}

MorphContext WavetableBank::buildMorphContext (float positionNorm, double phaseInc) const noexcept
{
    MorphContext ctx;
    positionNorm = std::clamp (positionNorm, 0.0f, 1.0f);
    const float scaled = positionNorm * static_cast<float> (kWavetableCount - 1);
    ctx.waveIndex0 = static_cast<std::size_t> (scaled);
    ctx.waveIndex1 = std::min (ctx.waveIndex0 + 1, kWavetableCount - 1);
    ctx.morphFrac = scaled - static_cast<float> (ctx.waveIndex0);

    const float mipF = mipBlend (phaseInc);
    ctx.mipLow = static_cast<int> (std::floor (mipF));
    ctx.mipHigh = std::min (ctx.mipLow + 1, static_cast<int> (kMipLevels) - 1);
    ctx.mipXf = mipF - static_cast<float> (ctx.mipLow);
    return ctx;
}

float WavetableBank::sampleMorphContext (double phase01, const MorphContext& ctx) const noexcept
{
    const float a = sampleAt (mipLevels_[static_cast<std::size_t> (ctx.mipLow)][ctx.waveIndex0], phase01);
    const float b = sampleAt (mipLevels_[static_cast<std::size_t> (ctx.mipLow)][ctx.waveIndex1], phase01);
    const float morphLow = a + (b - a) * ctx.morphFrac;
    if (ctx.mipHigh == ctx.mipLow)
        return morphLow;
    const float c = sampleAt (mipLevels_[static_cast<std::size_t> (ctx.mipHigh)][ctx.waveIndex0], phase01);
    const float d = sampleAt (mipLevels_[static_cast<std::size_t> (ctx.mipHigh)][ctx.waveIndex1], phase01);
    const float morphHigh = c + (d - c) * ctx.morphFrac;
    return morphLow + (morphHigh - morphLow) * ctx.mipXf;
}

float WavetableBank::sampleSineContext (double phase01, const MorphContext& ctx) const noexcept
{
    const float a = sampleAt (mipLevels_[static_cast<std::size_t> (ctx.mipLow)][0], phase01);
    if (ctx.mipHigh == ctx.mipLow)
        return a;
    const float b = sampleAt (mipLevels_[static_cast<std::size_t> (ctx.mipHigh)][0], phase01);
    return a + (b - a) * ctx.mipXf;
}

float WavetableBank::sampleMorph (double phase01, float positionNorm, double phaseInc) const noexcept
{
    return sampleMorphContext (phase01, buildMorphContext (positionNorm, phaseInc));
}

float WavetableBank::sampleLegacyMorph (double phase01, float positionNorm, double phaseInc) const noexcept
{
    (void) phaseInc;
    positionNorm = std::clamp (positionNorm, 0.0f, 1.0f);
    const float scaled = positionNorm * static_cast<float> (kWavetableCount - 1);
    const auto i0 = static_cast<std::size_t> (scaled);
    const auto i1 = std::min (i0 + 1, kWavetableCount - 1);
    const float frac = scaled - static_cast<float> (i0);
    const float a = sampleAt (legacyTables_[i0], phase01);
    const float b = sampleAt (legacyTables_[i1], phase01);
    return a + (b - a) * frac;
}

float WavetableBank::sampleSine (double phase01, double phaseInc) const noexcept
{
    return sampleSineContext (phase01, buildMorphContext (0.0f, phaseInc));
}

} // namespace wave9090::dsp