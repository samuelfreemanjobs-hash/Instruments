#include "DSP/Filter/ZdfMultimode.h"
#include "DSP/ZdfMultimodePass5.h"
#include "EliteFilterResRender.h"
#include "Engine/VoiceManager.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{

struct SrMetrics
{
    float peakGainDb = 0.0f;
    float idleSelfOscDb = -120.0f;
};

SrMetrics measureFilterAtSr (double sr, bool usePass5) noexcept
{
    SrMetrics m;
    if (usePass5)
    {
        m.peakGainDb = wave9090::test::pass5::ZdfMultimode::measureResonancePeakGainDb (sr);
        m.idleSelfOscDb = wave9090::test::pass5::ZdfMultimode::measureSelfOscIdlePeakDb (sr);
    }
    else
    {
        m.peakGainDb = wave9090::dsp::ZdfMultimode::measureResonancePeakGainDb (sr);
        m.idleSelfOscDb = wave9090::dsp::ZdfMultimode::measureSelfOscIdlePeakDb (sr);
    }
    return m;
}

float peakSpreadDb (const SrMetrics& a, const SrMetrics& b, const SrMetrics& c) noexcept
{
    const float p0 = a.peakGainDb;
    const float p1 = b.peakGainDb;
    const float p2 = c.peakGainDb;
    return std::max ({ p0, p1, p2 }) - std::min ({ p0, p1, p2 });
}

float peakOf (const std::vector<float>& x, std::size_t skip)
{
    float peak = 0.0f;
    for (std::size_t i = skip; i < x.size(); ++i)
        peak = std::max (peak, std::abs (x[i]));
    return peak;
}

float steadyLpPeakDb (wave9090::dsp::ZdfMultimode& filter, float resonanceNorm) noexcept
{
    constexpr float kCutoffNorm = 0.42f;
    constexpr float kInAmp = 0.18f;
    constexpr double sr = 44100.0;
    const float fcHz = 20.0f + std::pow (kCutoffNorm, 2.2f) * 19800.0f;
    filter.prepare (sr);
    filter.setMode (wave9090::dsp::ZdfMultimode::Mode::lowPass24);
    filter.reset();
    filter.snapTo (kCutoffNorm, resonanceNorm);
    const int n = static_cast<int> (sr * 1.2);
    const int skip = static_cast<int> (sr * 0.4);
    float peak = 0.0f;
    double phase = 0.0;
    const double phaseInc = 2.0 * 3.141592653589793 * static_cast<double> (fcHz) / sr;
    for (int i = 0; i < n; ++i)
    {
        const float x = kInAmp * static_cast<float> (std::sin (phase));
        phase += phaseInc;
        const float y = filter.process (x, kCutoffNorm, resonanceNorm);
        if (i >= skip)
            peak = std::max (peak, std::abs (y));
    }
    return 20.0f * std::log10 (peak / kInAmp + 1.0e-12f);
}

} // namespace

int main()
{
    const double srs[] = { 44100.0, 48000.0, 96000.0 };
    SrMetrics pass5[3];
    SrMetrics prod[3];
    for (int i = 0; i < 3; ++i)
    {
        pass5[i] = measureFilterAtSr (srs[i], true);
        prod[i] = measureFilterAtSr (srs[i], false);
    }

    const float spreadBefore = peakSpreadDb (pass5[0], pass5[1], pass5[2]);
    const float spreadAfter = peakSpreadDb (prod[0], prod[1], prod[2]);

    constexpr float kMaxSpreadAfterDb = 1.35f;
    if (spreadAfter > kMaxSpreadAfterDb)
    {
        std::cerr << "pass6 filter peak SR spread after=" << spreadAfter << " exceeds " << kMaxSpreadAfterDb << '\n';
        return EXIT_FAILURE;
    }
    wave9090::dsp::ZdfMultimode kneeFilter;
    float prevPeakDb = steadyLpPeakDb (kneeFilter, 0.25f);
    constexpr float kMaxKneeStepDb = 0.35f;
    for (int step = 1; step <= 120; ++step)
    {
        const float res = 0.25f + (0.31f - 0.25f) * static_cast<float> (step) / 120.0f;
        const float peakDb = steadyLpPeakDb (kneeFilter, res);
        if (std::abs (peakDb - prevPeakDb) > kMaxKneeStepDb)
        {
            std::cerr << "pass6 resonance knee step at res=" << res << " delta_dB=" << (peakDb - prevPeakDb) << '\n';
            return EXIT_FAILURE;
        }
        prevPeakDb = peakDb;
    }

    for (int i = 0; i < 3; ++i)
    {
        if (prod[i].idleSelfOscDb > pass5[i].idleSelfOscDb + 0.5f)
        {
            std::cerr << "pass6 idle self-osc worse than pass5 sr=" << srs[i]
                      << " pass5=" << pass5[i].idleSelfOscDb << " prod=" << prod[i].idleSelfOscDb << '\n';
            return EXIT_FAILURE;
        }
    }

    if (prod[0].peakGainDb > pass5[0].peakGainDb - 1.0f)
    {
        std::cerr << "pass6 resonance peak not meaningfully tamed at 44.1k\n";
        return EXIT_FAILURE;
    }

    constexpr double sr = 44100.0;
    constexpr int samples = static_cast<int> (sr * 2.5);
    const auto beforeVm = wave9090::test::renderTrapResSquelch<wave9090::test::Pass5FilterVoiceManager> (sr, samples);
    const auto afterVm = wave9090::test::renderTrapResSquelch<wave9090::engine::VoiceManager> (sr, samples);

    if (beforeVm.empty() || afterVm.empty())
    {
        std::cerr << "trap res squelch render empty\n";
        return EXIT_FAILURE;
    }

    const float rawPeak = peakOf (afterVm, static_cast<std::size_t> (sr * 0.1));
    if (rawPeak < 0.02f)
    {
        std::cerr << "trap res squelch too quiet\n";
        return EXIT_FAILURE;
    }

    std::cout << "FilterResonanceTests OK spread_before_dB=" << spreadBefore
              << " spread_after_dB=" << spreadAfter
              << " peak441_after_dB=" << prod[0].peakGainDb << '\n';
    return EXIT_SUCCESS;
}