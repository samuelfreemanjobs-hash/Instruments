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
    if (spreadBefore > 0.2f && spreadAfter > spreadBefore - 0.35f)
    {
        std::cerr << "pass6 filter SR spread not improved enough before=" << spreadBefore << " after=" << spreadAfter << '\n';
        return EXIT_FAILURE;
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