#pragma once

#include "DSP/ZdfMultimodePass7RawRes.h"
#include "EliteFilterResRender.h"
#include "Engine/SynthParams.h"
#include "Engine/VoiceManager.h"

#include <cmath>
#include <vector>

namespace wave9090::test
{

struct ParamAutomationZipperMetrics
{
    double diffRmsVsSignalRmsDb = 0.0;
    double maxJumpVsSustainRmsDb = 0.0;
    /** Max |Δsample| at host block edges vs sustain RMS (isolates stepped-parameter edges). */
    double blockEdgeMaxJumpVsSustainRmsDb = 0.0;
};

namespace detail
{

inline SynthParams makePhonk808SubAutomationParams() noexcept
{
    SynthParams p;
    p.wtPosition = 0.12f;
    p.filterCutoff = 0.3f;
    p.filterRes = 0.15f;
    p.filterDestructive = true;
    p.drive = 0.55f;
    p.crush = 0.3f;
    p.subLevel = 1.0f;
    p.detuneCents = 8.0f;
    p.stereoWidth = 0.25f;
    p.tapeWobble = 0.22f;
    p.ampAttack = 0.002f;
    p.ampDecay = 0.38f;
    p.ampSustain = 0.92f;
    p.ampRelease = 0.28f;
    p.filtAttack = 0.004f;
    p.filtDecay = 0.55f;
    p.filtSustain = 0.35f;
    p.filtRelease = 0.45f;
    p.filtEnvAmt = 0.35f;
    return p;
}

inline double rmsOfRange (const std::vector<float>& x, std::size_t i0, std::size_t i1)
{
    if (i1 <= i0)
        return 0.0;
    double sum = 0.0;
    for (std::size_t i = i0; i < i1; ++i)
    {
        const double v = static_cast<double> (x[i]);
        sum += v * v;
    }
    return std::sqrt (sum / static_cast<double> (i1 - i0));
}

inline ParamAutomationZipperMetrics analyseAutomationWindow (const std::vector<float>& mono,
                                                              double sampleRate,
                                                              double winStartMs,
                                                              double winEndMs)
{
    const std::size_t i0 = static_cast<std::size_t> (winStartMs * 0.001 * sampleRate);
    const std::size_t i1 = std::min (mono.size(), static_cast<std::size_t> (winEndMs * 0.001 * sampleRate));
    ParamAutomationZipperMetrics m;
    if (i1 <= i0 + 4)
        return m;

    float maxJump = 0.0f;
    for (std::size_t i = i0 + 1; i < i1; ++i)
        maxJump = std::max (maxJump, std::abs (mono[i] - mono[i - 1]));

    const double sustainRms = std::max (rmsOfRange (mono, i0, i1), 1.0e-6);
    m.maxJumpVsSustainRmsDb = 20.0 * std::log10 (static_cast<double> (maxJump) / sustainRms + 1.0e-12);

    float blockEdgeJump = 0.0f;
    constexpr int kAutomationBlock = 64;
    for (std::size_t i = i0 + 1; i < i1; ++i)
    {
        if ((i % static_cast<std::size_t> (kAutomationBlock)) == 0)
            blockEdgeJump = std::max (blockEdgeJump, std::abs (mono[i] - mono[i - 1]));
    }
    m.blockEdgeMaxJumpVsSustainRmsDb =
        20.0 * std::log10 (static_cast<double> (blockEdgeJump) / sustainRms + 1.0e-12);

    double diffSum = 0.0;
    for (std::size_t i = i0 + 1; i < i1; ++i)
    {
        const double d = static_cast<double> (mono[i] - mono[i - 1]);
        diffSum += d * d;
    }
    const double diffRms = std::sqrt (diffSum / static_cast<double> (i1 - i0 - 1));
    m.diffRmsVsSignalRmsDb = 20.0 * std::log10 (diffRms / sustainRms + 1.0e-12);
    return m;
}

template <typename VoiceManagerT>
std::vector<float> renderBlockRateResAutomation (double sampleRate, int numSamples, int automationBlock)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    SynthParams p = makeTrapResSquelchParams();
    p.filterRes = 0.55f;
    voices.setParams (p);
    voices.noteOn (52, 0.94f);

    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    int pos = 0;
    int step = 0;
    while (pos < numSamples)
    {
        const int chunk = std::min (automationBlock, numSamples - pos);
        p.filterRes = (step & 1) != 0 ? 0.86f : 0.38f;
        voices.setParams (p);
        voices.render (l.data() + pos, r.data() + pos, chunk);
        pos += chunk;
        ++step;
    }

    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

template <typename VoiceManagerT>
std::vector<float> renderBlockRateSubAutomation (double sampleRate, int numSamples, int automationBlock)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    SynthParams p = makePhonk808SubAutomationParams();
    p.subLevel = 0.55f;
    voices.setParams (p);
    voices.noteOn (36, 0.96f);

    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    int pos = 0;
    int step = 0;
    while (pos < numSamples)
    {
        const int chunk = std::min (automationBlock, numSamples - pos);
        p.subLevel = (step & 1) != 0 ? 0.96f : 0.32f;
        voices.setParams (p);
        voices.render (l.data() + pos, r.data() + pos, chunk);
        pos += chunk;
        ++step;
    }

    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

} // namespace detail

using Pass6MacroFilterVoice = wave9090::test::bench::BenchVoice<dsp::DestructiveStage,
                                                                  dsp::Oversampler2x,
                                                                  wave9090::test::bench::CurrentOsPolicy,
                                                                  dsp::TapeWobble,
                                                                  dsp::ZdfMultimode,
                                                                  false>;
using Pass6MacroVoiceManager = wave9090::test::bench::BenchVoiceManager<Pass6MacroFilterVoice>;

using Pass7RawTanhFilterVoice = wave9090::test::bench::BenchVoice<dsp::DestructiveStage,
                                                                    dsp::Oversampler2x,
                                                                    wave9090::test::bench::CurrentOsPolicy,
                                                                    dsp::TapeWobble,
                                                                    pass7raw::ZdfMultimode,
                                                                    true>;
using Pass7RawTanhVoiceManager = wave9090::test::bench::BenchVoiceManager<Pass7RawTanhFilterVoice>;

template <typename VoiceManagerT>
ParamAutomationZipperMetrics measureResAutomationZipper (double sampleRate)
{
    constexpr int kAutomationBlock = 64;
    constexpr int kSamples = 44100 * 2;
    const auto mono = detail::renderBlockRateResAutomation<VoiceManagerT> (sampleRate, kSamples, kAutomationBlock);
    return detail::analyseAutomationWindow (mono, sampleRate, 400.0, 1800.0);
}

template <typename VoiceManagerT>
ParamAutomationZipperMetrics measureSubAutomationZipper (double sampleRate)
{
    constexpr int kAutomationBlock = 64;
    constexpr int kSamples = 44100 * 2;
    const auto mono = detail::renderBlockRateSubAutomation<VoiceManagerT> (sampleRate, kSamples, kAutomationBlock);
    return detail::analyseAutomationWindow (mono, sampleRate, 350.0, 1750.0);
}

template <typename VoiceManagerT>
std::vector<float> renderResAutomationDemo (double sampleRate, int numSamples)
{
    return detail::renderBlockRateResAutomation<VoiceManagerT> (sampleRate, numSamples, 64);
}

template <typename VoiceManagerT>
std::vector<float> renderSubAutomationDemo (double sampleRate, int numSamples)
{
    return detail::renderBlockRateSubAutomation<VoiceManagerT> (sampleRate, numSamples, 64);
}

} // namespace wave9090::test