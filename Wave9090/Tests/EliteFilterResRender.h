#pragma once

#include "Engine/SynthParams.h"
#include "Engine/BenchVoice.h"
#include "DSP/Effects/DestructiveStage.h"
#include "DSP/Oversampler2x.h"
#include "DSP/ZdfMultimodePass5.h"

#include <vector>

namespace wave9090::test
{

inline SynthParams makeTrapResSquelchParams() noexcept
{
    SynthParams p;
    p.wtPosition = 0.52f;
    p.filterCutoff = 0.18f;
    p.filterRes = 0.88f;
    p.filterDestructive = false;
    p.drive = 0.32f;
    p.crush = 0.08f;
    p.subLevel = 0.55f;
    p.detuneCents = 14.0f;
    p.stereoWidth = 0.55f;
    p.tapeWobble = 0.08f;
    p.ampAttack = 0.001f;
    p.ampDecay = 0.22f;
    p.ampSustain = 0.78f;
    p.ampRelease = 0.25f;
    p.filtAttack = 0.001f;
    p.filtDecay = 0.18f;
    p.filtSustain = 0.22f;
    p.filtRelease = 0.35f;
    p.filtEnvAmt = 0.72f;
    return p;
}

using Pass5FilterVoice = wave9090::test::bench::BenchVoice<dsp::DestructiveStage,
                                                            dsp::Oversampler2x,
                                                            wave9090::test::bench::CurrentOsPolicy,
                                                            dsp::TapeWobble,
                                                            pass5::ZdfMultimode>;
using Pass5FilterVoiceManager = wave9090::test::bench::BenchVoiceManager<Pass5FilterVoice>;

using ProdFilterVoice = wave9090::test::bench::BenchVoice<dsp::DestructiveStage,
                                                           dsp::Oversampler2x,
                                                           wave9090::test::bench::CurrentOsPolicy,
                                                           dsp::TapeWobble,
                                                           dsp::ZdfMultimode>;
using ProdFilterVoiceManager = wave9090::test::bench::BenchVoiceManager<ProdFilterVoice>;

template <typename VoiceManagerT>
std::vector<float> renderTrapResSquelch (double sampleRate, int numSamples)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    voices.setParams (makeTrapResSquelchParams());
    voices.noteOn (52, 0.94f);
    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), numSamples);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

} // namespace wave9090::test