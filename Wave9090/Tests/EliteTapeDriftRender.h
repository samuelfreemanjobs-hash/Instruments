#pragma once

#include "Engine/VoiceManager.h"
#include "Engine/SynthParams.h"
#include "Engine/BenchVoice.h"
#include "DSP/Effects/DestructiveStage.h"
#include "DSP/Oversampler2x.h"
#include "DSP/Effects/TapeWobble.h"
#include "DSP/TapeWobbleLegacy.h"

#include <vector>

namespace wave9090::test
{

inline SynthParams makeTapeDriftLoFiParams() noexcept
{
    SynthParams p;
    p.wtPosition = 0.28f;
    p.filterCutoff = 0.42f;
    p.filterRes = 0.22f;
    p.filterDestructive = false;
    p.drive = 0.18f;
    p.crush = 0.05f;
    p.subLevel = 0.85f;
    p.detuneCents = 11.0f;
    p.stereoWidth = 0.4f;
    p.tapeWobble = 0.72f;
    p.ampAttack = 0.004f;
    p.ampDecay = 0.45f;
    p.ampSustain = 0.88f;
    p.ampRelease = 0.35f;
    p.filtAttack = 0.01f;
    p.filtDecay = 0.6f;
    p.filtSustain = 0.4f;
    p.filtRelease = 0.5f;
    p.filtEnvAmt = 0.25f;
    return p;
}

using LegacyTapeVoice = bench::BenchVoice<dsp::DestructiveStage,
                                          dsp::Oversampler2x,
                                          bench::CurrentOsPolicy,
                                          legacy::TapeWobble>;
using LegacyTapeVoiceManager = bench::BenchVoiceManager<LegacyTapeVoice>;

template <typename VoiceManagerT>
std::vector<float> renderTapeDriftVoiceManager (double sampleRate, int numSamples)
{
    VoiceManagerT voices;
    voices.prepare (sampleRate);
    voices.setParams (makeTapeDriftLoFiParams());
    voices.noteOn (42, 0.92f);
    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), numSamples);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

} // namespace wave9090::test