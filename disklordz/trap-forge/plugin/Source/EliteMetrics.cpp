#include "EliteMetrics.h"

#include <algorithm>
#include <complex>
#include <numeric>

namespace trapforge::elite
{
namespace
{

float linearToDbfs (float linear)
{
    if (linear <= 1.0e-12f)
        return -120.0f;
    return 20.0f * std::log10 (linear);
}

float peakLinearOf (const std::vector<float>& mono)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));
    return peak;
}

} // namespace

float maxSampleToSampleJump (const std::vector<float>& mono)
{
    if (mono.size() < 2)
        return 0.0f;
    float maxJump = 0.0f;
    for (std::size_t i = 1; i < mono.size(); ++i)
        maxJump = std::max (maxJump, std::abs (mono[i] - mono[i - 1]));
    return maxJump;
}

float aliasEnergyAboveHzDb (const std::vector<float>& mono, double sampleRate, double minHz)
{
    constexpr std::size_t kMaxFftLen = 8192;
    std::vector<float> slice = mono;
    if (slice.size() > kMaxFftLen)
        slice.assign (mono.begin(), mono.begin() + static_cast<std::ptrdiff_t> (kMaxFftLen));

    const std::size_t n = slice.size();
    if (n < 64)
        return -120.0f;

    std::vector<float> windowed (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const float w = 0.5f * (1.0f - std::cos ((2.0f * float (M_PI) * static_cast<float> (i)) / static_cast<float> (n - 1)));
        windowed[i] = slice[i] * w;
    }

    double aliasEnergy = 0.0;
    double totalEnergy = 0.0;
    const std::size_t kMax = n / 2;
    for (std::size_t k = 0; k < kMax; ++k)
    {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const double ang = -2.0 * M_PI * static_cast<double> (k) * static_cast<double> (i) / static_cast<double> (n);
            re += static_cast<double> (windowed[i]) * std::cos (ang);
            im += static_cast<double> (windowed[i]) * std::sin (ang);
        }
        const double mag2 = re * re + im * im;
        totalEnergy += mag2;
        const double freq = static_cast<double> (k) * sampleRate / static_cast<double> (n);
        if (freq >= minHz)
            aliasEnergy += mag2;
    }

    if (totalEnergy <= 1.0e-24 || aliasEnergy <= 1.0e-24)
        return -120.0f;
    return linearToDbfs (static_cast<float> (std::sqrt (aliasEnergy / totalEnergy)));
}

float fundamentalToAliasRatioDb (const std::vector<float>& mono,
                                 double sampleRate,
                                 float fLowHz,
                                 float fHighHz,
                                 float aliasMinHz)
{
    const std::size_t n = mono.size();
    if (n < 128)
        return -120.0f;

    std::size_t kLow = static_cast<std::size_t> (std::floor (fLowHz * static_cast<float> (n) / static_cast<float> (sampleRate)));
    std::size_t kHigh = static_cast<std::size_t> (std::ceil (fHighHz * static_cast<float> (n) / static_cast<float> (sampleRate)));
    std::size_t kAlias = static_cast<std::size_t> (std::ceil (aliasMinHz * static_cast<float> (n) / static_cast<float> (sampleRate)));
    kHigh = std::min (kHigh, n / 2);
    kAlias = std::min (kAlias, n / 2);

    auto binEnergy = [&] (std::size_t k) -> double
    {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const double ang = -2.0 * M_PI * static_cast<double> (k) * static_cast<double> (i) / static_cast<double> (n);
            re += static_cast<double> (mono[i]) * std::cos (ang);
            im += static_cast<double> (mono[i]) * std::sin (ang);
        }
        return re * re + im * im;
    };

    double fund = 0.0;
    for (std::size_t k = kLow; k <= kHigh && k < n / 2; ++k)
        fund += binEnergy (k);

    double alias = 0.0;
    for (std::size_t k = kAlias; k < n / 2; ++k)
        alias += binEnergy (k);

    if (fund <= 1.0e-24 || alias <= 1.0e-24)
        return -120.0f;
    return linearToDbfs (static_cast<float> (std::sqrt (alias / fund)));
}

float computeGlideDfdtJumpHzPerS (double sampleRate,
                                  float f0,
                                  float targetHz,
                                  float glideMs,
                                  float glideExponent)
{
    const float glideT = glideMs / 1000.0f;
    if (glideT <= 0.0f || std::abs (targetHz - f0) < 0.01f)
        return 0.0f;

    // Legacy power-law glide: df/dt jumps from (target-f0)*exp/glideT to 0 at t == glideT.
    return std::abs ((targetHz - f0) * glideExponent / glideT);
}

float glideEndWindowMaxJump (const std::vector<float>& mono, double sampleRate, float glideMs)
{
    const float glideT = glideMs / 1000.0f;
    if (glideT <= 0.0f || mono.size() < 8)
        return 0.0f;

    const int center = static_cast<int> (std::floor (glideT * sampleRate));
    const int win = static_cast<int> (0.002 * sampleRate);
    const int i0 = std::max (1, center - win);
    const int i1 = std::min (static_cast<int> (mono.size()) - 1, center + win);
    float maxJump = 0.0f;
    for (int i = i0; i < i1; ++i)
        maxJump = std::max (maxJump, std::abs (mono[i] - mono[i - 1]));
    return maxJump;
}

float bandBinEnergy (const std::vector<float>& mono, std::size_t kLow, std::size_t kHigh)
{
    const std::size_t n = mono.size();
    if (n < 4 || kHigh <= kLow)
        return 0.0f;

    double energy = 0.0;
    for (std::size_t k = kLow; k <= kHigh && k < n / 2; ++k)
    {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const double ang = -2.0 * M_PI * static_cast<double> (k) * static_cast<double> (i) / static_cast<double> (n);
            re += static_cast<double> (mono[i]) * std::cos (ang);
            im += static_cast<double> (mono[i]) * std::sin (ang);
        }
        energy += re * re + im * im;
    }
    return static_cast<float> (energy);
}

float bandEnergyRatioDb (const std::vector<float>& mono,
                         double sampleRate,
                         float fLowHz,
                         float fHighHz,
                         float bodyLowHz,
                         float bodyHighHz)
{
    const std::size_t n = mono.size();
    if (n < 128)
        return -120.0f;

    auto kOf = [n, sampleRate] (float f) -> std::size_t
    {
        return static_cast<std::size_t> (std::round (f * static_cast<float> (n) / static_cast<float> (sampleRate)));
    };

    const std::size_t snapLo = kOf (fLowHz);
    const std::size_t snapHi = kOf (fHighHz);
    const std::size_t bodyLo = kOf (bodyLowHz);
    const std::size_t bodyHi = kOf (bodyHighHz);

    const float snap = bandBinEnergy (mono, snapLo, snapHi);
    const float body = bandBinEnergy (mono, bodyLo, bodyHi);
    if (snap <= 1.0e-24f || body <= 1.0e-24f)
        return -120.0f;
    return linearToDbfs (std::sqrt (snap / body));
}

float attackOnsetMaxJumpNormalized (const std::vector<float>& mono, double sampleRate, float winSeconds)
{
    if (mono.size() < 4)
        return 0.0f;

    const int win = std::max (1, static_cast<int> (winSeconds * sampleRate));
    const int i1 = std::min (static_cast<int> (mono.size()) - 1, win);
    float localPeak = 0.0f;
    for (int i = 0; i <= i1; ++i)
        localPeak = std::max (localPeak, std::abs (mono[static_cast<std::size_t> (i)]));
    if (localPeak <= 1.0e-8f)
        return 0.0f;

    float maxJump = 0.0f;
    for (int i = 1; i <= i1; ++i)
        maxJump = std::max (maxJump, std::abs (mono[static_cast<std::size_t> (i)] - mono[static_cast<std::size_t> (i - 1)]));
    return maxJump / localPeak;
}

float glideEndWindowMaxJumpNormalized (const std::vector<float>& mono, double sampleRate, float glideMs)
{
    const float glideT = glideMs / 1000.0f;
    if (glideT <= 0.0f || mono.size() < 8)
        return 0.0f;

    const int center = static_cast<int> (std::floor (glideT * sampleRate));
    const int win = static_cast<int> (0.002 * sampleRate);
    const int i0 = std::max (0, center - win);
    const int i1 = std::min (static_cast<int> (mono.size()) - 1, center + win);
    float localPeak = 0.0f;
    for (int i = i0; i <= i1; ++i)
        localPeak = std::max (localPeak, std::abs (mono[static_cast<std::size_t> (i)]));
    if (localPeak <= 1.0e-8f)
        return 0.0f;
    return glideEndWindowMaxJump (mono, sampleRate, glideMs) / localPeak;
}

std::vector<float> sliceTimeWindow (const std::vector<float>& mono, double sampleRate, float t0, float t1)
{
    const int i0 = std::max (0, static_cast<int> (std::floor (t0 * sampleRate)));
    const int i1 = std::min (static_cast<int> (mono.size()), static_cast<int> (std::ceil (t1 * sampleRate)));
    if (i1 <= i0)
        return {};
    return std::vector<float> (mono.begin() + i0, mono.begin() + i1);
}

float bandRmsDbfsInTimeWindow (const std::vector<float>& mono,
                               double sampleRate,
                               float windowStartS,
                               float windowEndS,
                               float fLowHz,
                               float fHighHz)
{
    auto seg = sliceTimeWindow (mono, sampleRate, windowStartS, windowEndS);
    const std::size_t n = seg.size();
    if (n < 64)
        return -120.0f;

    for (std::size_t i = 0; i < n; ++i)
    {
        const float w = 0.5f * (1.0f - std::cos ((2.0f * float (M_PI) * static_cast<float> (i)) / static_cast<float> (n - 1)));
        seg[i] *= w;
    }

    auto kOf = [n, sampleRate] (float f) -> std::size_t
    {
        return static_cast<std::size_t> (std::round (f * static_cast<float> (n) / static_cast<float> (sampleRate)));
    };

    const float energy = bandBinEnergy (seg, kOf (fLowHz), kOf (fHighHz));
    if (energy <= 1.0e-24f)
        return -120.0f;
    const float rms = std::sqrt (energy) / static_cast<float> (n);
    return linearToDbfs (rms);
}

float wirePeakProminenceDb (const std::vector<float>& mono,
                            double sampleRate,
                            float windowStartS,
                            float windowEndS,
                            float wireLowHz,
                            float wireHighHz,
                            float refLowHz,
                            float refHighHz)
{
    auto seg = sliceTimeWindow (mono, sampleRate, windowStartS, windowEndS);
    const std::size_t n = seg.size();
    if (n < 64)
        return -120.0f;

    for (std::size_t i = 0; i < n; ++i)
    {
        const float w = 0.5f * (1.0f - std::cos ((2.0f * float (M_PI) * static_cast<float> (i)) / static_cast<float> (n - 1)));
        seg[i] *= w;
    }

    auto binMag = [&] (std::size_t k) -> double
    {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const double ang = -2.0 * M_PI * static_cast<double> (k) * static_cast<double> (i) / static_cast<double> (n);
            re += static_cast<double> (seg[i]) * std::cos (ang);
            im += static_cast<double> (seg[i]) * std::sin (ang);
        }
        return std::sqrt (re * re + im * im);
    };

    auto kOf = [n, sampleRate] (float f) -> std::size_t
    {
        return static_cast<std::size_t> (std::round (f * static_cast<float> (n) / static_cast<float> (sampleRate)));
    };

    const std::size_t wLo = kOf (wireLowHz);
    const std::size_t wHi = kOf (wireHighHz);
    const std::size_t rLo = kOf (refLowHz);
    const std::size_t rHi = kOf (refHighHz);

    double wirePeak = 0.0;
    for (std::size_t k = wLo; k <= wHi && k < n / 2; ++k)
        wirePeak = std::max (wirePeak, binMag (k));

    double refSum = 0.0;
    int refCount = 0;
    for (std::size_t k = rLo; k <= rHi && k < n / 2; ++k)
    {
        refSum += binMag (k);
        ++refCount;
    }
    if (wirePeak <= 1.0e-24 || refCount <= 0)
        return -120.0f;
    const double refMean = refSum / static_cast<double> (refCount);
    if (refMean <= 1.0e-24)
        return -120.0f;
    return linearToDbfs (static_cast<float> (wirePeak / refMean));
}

RenderMetrics analyzeMonoRender (const std::vector<float>& mono, double sampleRate, float glideMs)
{
    RenderMetrics m;
    m.peakLinear = peakLinearOf (mono);
    m.peakDbfs = linearToDbfs (m.peakLinear);
    m.maxSampleJump = maxSampleToSampleJump (mono);
    m.aliasEnergyAbove4kDb = aliasEnergyAboveHzDb (mono, sampleRate, 4000.0);

    const std::size_t start = static_cast<std::size_t> (0.06 * sampleRate);
    const std::size_t len = static_cast<std::size_t> (0.12 * sampleRate);
    if (start + len < mono.size())
    {
        std::vector<float> seg (mono.begin() + static_cast<std::ptrdiff_t> (start),
                                mono.begin() + static_cast<std::ptrdiff_t> (start + len));
        m.subBandRatioDb = fundamentalToAliasRatioDb (seg, sampleRate, 35.0f, 120.0f, 4000.0f);
    }

    (void) glideMs;
    return m;
}

} // namespace trapforge::elite