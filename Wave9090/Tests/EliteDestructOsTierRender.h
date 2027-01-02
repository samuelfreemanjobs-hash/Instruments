#pragma once

#include "EliteParamSmoothRender.h"
#include "Engine/VoiceManager.h"
#include "Engine/BenchVoice.h"
#include "DSP/Effects/DestructiveStage.h"
#include "DSP/Oversampler2x.h"
#include "DSP/Effects/TapeWobble.h"
#include "DSP/Filter/ZdfMultimode.h"
#include "Engine/DestructOsPolicy.h"

#include <cmath>
#include <vector>

namespace wave9090::test
{

struct DestructOsTierZipperMetrics
{
    double diffRmsVsSignalRmsDb = 0.0;
    double maxJumpVsSustainRmsDb = 0.0;
};

using Pass7ControlRateTierVoice = bench::BenchVoice<dsp::DestructiveStage,
                                                    dsp::Oversampler2x,
                                                    bench::CurrentOsPolicy,
                                                    dsp::TapeWobble,
                                                    dsp::ZdfMultimode,
                                                    true>;
using Pass7ControlRateTierVoiceManager = bench::BenchVoiceManager<Pass7ControlRateTierVoice>;

template <typename VoiceManagerT>
DestructOsTierZipperMetrics measureDestructOsTierAutomation (double sampleRate)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    SynthParams p;
    p.wtPosition = 0.18f;
    p.filterCutoff = 0.4f;
    p.filterRes = 0.22f;
    p.filterDestructive = true;
    p.drive = 0.08f;
    p.crush = 0.05f;
    p.subLevel = 0.5f;
    voices.setParams (p);
    voices.noteOn (40, 0.93f);

    constexpr int kAutomationBlock = 64;
    const int kSamples = static_cast<int> (sampleRate * 2.0);
    std::vector<float> l (static_cast<std::size_t> (kSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    int pos = 0;
    int step = 0;
    while (pos < kSamples)
    {
        const int chunk = std::min (kAutomationBlock, kSamples - pos);
        p.drive = (step & 1) != 0 ? 0.45f : 0.08f;
        p.crush = (step & 1) != 0 ? 0.42f : 0.05f;
        voices.setParams (p);
        voices.render (l.data() + pos, r.data() + pos, chunk);
        pos += chunk;
        ++step;
    }

    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);

    const auto z = detail::analyseAutomationWindow (mono, sampleRate, 400.0, 1800.0);
    DestructOsTierZipperMetrics m;
    m.diffRmsVsSignalRmsDb = z.diffRmsVsSignalRmsDb;
    m.maxJumpVsSustainRmsDb = z.maxJumpVsSustainRmsDb;
    return m;
}

template <typename VoiceManagerT>
std::vector<float> renderDestructOsTierDemo (double sampleRate, int numSamples)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    SynthParams p;
    p.wtPosition = 0.18f;
    p.filterCutoff = 0.4f;
    p.filterRes = 0.22f;
    p.filterDestructive = true;
    voices.setParams (p);
    voices.noteOn (40, 0.93f);

    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    int pos = 0;
    int step = 0;
    while (pos < numSamples)
    {
        const int chunk = std::min (64, numSamples - pos);
        p.drive = (step & 1) != 0 ? 0.45f : 0.08f;
        p.crush = (step & 1) != 0 ? 0.42f : 0.05f;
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

} // namespace wave9090::test