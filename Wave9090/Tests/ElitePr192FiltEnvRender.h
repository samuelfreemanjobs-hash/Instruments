#pragma once

/** PR #192-equivalent filter-envelope pluck render for paired elite metrics. */
#include "DSP/AdsrEnvelope.h"
#include "DSP/DspUtils.h"
#include "DSP/WavetableBank.h"
#include "Engine/SynthParams.h"
#include "DSP/ZdfMultimodePr192.h"

#include <cmath>
#include <vector>

namespace wave9090::test
{

inline wave9090::SynthParams makeFiltEnvPluckParams() noexcept
{
    wave9090::SynthParams p;
    p.wtPosition = 0.58f;
    p.filterCutoff = 0.06f;
    p.filterRes = 0.78f;
    p.filtAttack = 0.004f;
    p.filtDecay = 0.45f;
    p.filtSustain = 0.12f;
    p.filtRelease = 0.5f;
    p.filtEnvAmt = 1.0f;
    p.ampAttack = 0.008f;
    p.ampDecay = 1.0f;
    p.ampSustain = 0.88f;
    p.ampRelease = 0.4f;
    return p;
}

inline std::vector<float> renderFiltEnvPr192Mono (double sampleRate, int numSamples)
{
    wave9090::dsp::WavetableBank bank;
    bank.rebuild();
    const auto params = makeFiltEnvPluckParams();
    constexpr int kMidi = 45;
    constexpr float kVelocity = 0.9f;

    wave9090::dsp::AdsrEnvelope ampEnv;
    wave9090::dsp::AdsrEnvelope filtEnv;
    ampEnv.setSampleRate (sampleRate);
    filtEnv.setSampleRate (sampleRate);
    ampEnv.setParams (params.ampAttack, params.ampDecay, params.ampSustain, params.ampRelease, 1.15f);
    filtEnv.setParams (params.filtAttack, params.filtDecay, params.filtSustain, params.filtRelease, 1.0f);

    wave9090::dsp::ParamSmoother cutoffSmoother;
    cutoffSmoother.prepare (sampleRate);
    cutoffSmoother.setTimeMs (12.0f);
    cutoffSmoother.setTarget (params.filterCutoff);

    wave9090::test::pr192::ZdfMultimode filter;
    filter.prepare (sampleRate);
    filter.setMode (wave9090::test::pr192::ZdfMultimode::Mode::lowPass24);
    filter.reset();

    const float velAmp = 0.18f + 0.82f * std::pow (kVelocity, 0.75f);
    const float velCut = 0.35f + 0.65f * kVelocity;
    const float freq = static_cast<float> (440.0 * std::pow (2.0, (kMidi - 69) / 12.0));
    const double phaseInc = static_cast<double> (freq) / sampleRate;
    double phase = 0.07;
    const auto morph = bank.buildMorphContext (params.wtPosition, phaseInc);

    const int fadeInTotal = static_cast<int> (sampleRate * 0.0055);
    int fadeInSamples = fadeInTotal;

    ampEnv.noteOn();
    filtEnv.noteOn();

    std::vector<float> mono (static_cast<std::size_t> (numSamples), 0.0f);
    for (int i = 0; i < numSamples; ++i)
    {
        phase += phaseInc;
        float osc = bank.sampleMorphContext (phase, morph);

        const float filtEnvLvl = filtEnv.process();
        cutoffSmoother.setTarget (std::clamp ((params.filterCutoff + filtEnvLvl * params.filtEnvAmt) * velCut, 0.0f, 1.0f));
        const float cutoff = cutoffSmoother.process();

        float sampleL = filter.process (osc, cutoff, params.filterRes);
        float sampleR = filter.process (osc, cutoff, params.filterRes);

        const float amp = ampEnv.process() * velAmp;
        float fadeIn = 1.0f;
        if (fadeInSamples > 0 && fadeInTotal > 0)
        {
            fadeIn = 1.0f - static_cast<float> (fadeInSamples) / static_cast<float> (fadeInTotal);
            --fadeInSamples;
        }
        const float gain = amp * params.voiceGain * fadeIn;
        mono[static_cast<std::size_t> (i)] = 0.5f * (sampleL + sampleR) * gain;
    }
    return mono;
}

} // namespace wave9090::test