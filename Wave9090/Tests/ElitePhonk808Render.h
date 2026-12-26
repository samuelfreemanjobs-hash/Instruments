#pragma once

#include "Engine/VoiceManager.h"
#include "Engine/SynthParams.h"
#include "Engine/BenchVoice.h"
#include "DSP/DestructiveStagePr202.h"
#include "DSP/Oversampler2xPr202.h"
#include "DSP/Effects/DestructiveStage.h"
#include "DSP/Oversampler2x.h"

#include <cmath>
#include <vector>

namespace wave9090::test
{

namespace pr202 = wave9090::test::pr202;
namespace bench = wave9090::test::bench;

inline SynthParams makePhonk808Params() noexcept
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

using Pr202VoiceManager = bench::BenchVoiceManager<bench::BenchVoice<pr202::DestructiveStage,
                                                                    pr202::Oversampler2x,
                                                                    bench::Pr202OsPolicy>>;

template <typename VoiceManagerT>
std::vector<float> renderPhonk808VoiceManager (double sampleRate, int numSamples)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    voices.setParams (makePhonk808Params());
    voices.noteOn (36, 0.95f);
    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), numSamples);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

} // namespace wave9090::test