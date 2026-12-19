#pragma once

#include "DSP/AdsrEnvelope.h"
#include "DSP/DspUtils.h"
#include "DSP/Effects/TapeWobble.h"
#include "DSP/Filter/ZdfMultimode.h"
#include "DSP/WavetableBank.h"
#include "Engine/SynthParams.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace wave9090::test
{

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
    p.stereoWidth = 0.25f;
    return p;
}

template <typename DestructiveStageT, typename Oversampler2xT>
std::vector<float> renderPhonk808DestructChain (const wave9090::dsp::WavetableBank& bank,
                                                double sampleRate,
                                                int numSamples,
                                                bool usePr202OsThresholds)
{
    using namespace wave9090::dsp;
    const auto params = makePhonk808Params();
    constexpr int kMidi = 36;
    constexpr float kVelocity = 0.95f;

    AdsrEnvelope ampEnv;
    AdsrEnvelope filtEnv;
    ampEnv.setSampleRate (sampleRate);
    filtEnv.setSampleRate (sampleRate);
    ampEnv.setParams (params.ampAttack, params.ampDecay, params.ampSustain, params.ampRelease, 1.15f);
    filtEnv.setParams (params.filtAttack, params.filtDecay, params.filtSustain, params.filtRelease, 1.0f);

    ParamSmoother cutoffSmoother;
    ParamSmoother driveSmoother;
    ParamSmoother crushSmoother;
    cutoffSmoother.prepare (sampleRate);
    driveSmoother.prepare (sampleRate);
    crushSmoother.prepare (sampleRate);
    cutoffSmoother.setTimeMs (12.0f);
    driveSmoother.setTimeMs (6.0f);
    crushSmoother.setTimeMs (6.0f);
    driveSmoother.setTarget (params.drive);
    crushSmoother.setTarget (params.crush);

    ZdfMultimode filterL;
    ZdfMultimode filterR;
    filterL.prepare (sampleRate);
    filterR.prepare (sampleRate);
    filterL.setMode (ZdfMultimode::Mode::lowPass24);
    filterR.setMode (ZdfMultimode::Mode::lowPass24);

    DestructiveStageT destruct;
    destruct.prepare (sampleRate);
    Oversampler2xT destructOs;
    Oversampler2xT destructOs2;
    Oversampler2xT destructOs3;
    if constexpr (requires { destructOs.prepare (sampleRate); })
    {
        destructOs.prepare (sampleRate);
        destructOs2.prepare (sampleRate);
        destructOs3.prepare (sampleRate);
    }

    TapeWobble tape;
    tape.prepare (sampleRate);
    tape.setMacro (params.tapeWobble);

    const float velAmp = 0.18f + 0.82f * std::pow (kVelocity, 0.75f);
    const float velCut = 0.35f + 0.65f * kVelocity;
    const float baseFreq = static_cast<float> (440.0 * std::pow (2.0, (kMidi - 69) / 12.0));
    double phase = 0.07;
    const double phaseInc = static_cast<double> (baseFreq) / sampleRate;
    auto morph = bank.buildMorphContext (params.wtPosition, phaseInc);

    ampEnv.noteOn();
    filtEnv.noteOn();

    std::vector<float> mono (static_cast<std::size_t> (numSamples), 0.0f);
    std::uint32_t rng = 9090u;

    for (int i = 0; i < numSamples; ++i)
    {
        const float freq = baseFreq * tape.pitchMultiplier();
        const double inc = static_cast<double> (freq) / sampleRate;
        phase += inc;
        if ((i & 31) == 0)
            morph = bank.buildMorphContext (params.wtPosition, inc);
        float osc = bank.sampleMorphContext (phase, morph);
        osc += bank.sampleSineContext (phase * 0.5, bank.buildMorphContext (0.0f, phaseInc * 0.5f)) * params.subLevel * 0.55f;

        const float filtEnvLvl = filtEnv.process();
        cutoffSmoother.setTarget (std::clamp ((params.filterCutoff + filtEnvLvl * params.filtEnvAmt) * velCut, 0.0f, 1.0f));
        const float cutoff = cutoffSmoother.process();
        float sampleL = filterL.process (osc, cutoff, params.filterRes);
        float sampleR = filterR.process (osc, cutoff, params.filterRes);

        const float drive = driveSmoother.process();
        const float crush = crushSmoother.process();
        auto distortFn = [&] (float x) noexcept
        {
            return destruct.process (x, drive, crush, params.filterDestructive);
        };

        const bool heavy = usePr202OsThresholds
                               ? (params.filterDestructive && (drive > 0.25f || crush > 0.15f))
                               : (params.filterDestructive && (drive > 0.12f || crush > 0.06f));
        const bool quad = usePr202OsThresholds
                              ? (heavy && crush > 0.45f)
                              : (params.filterDestructive && (drive > 0.28f || crush > 0.18f));

        const bool oct = usePr202OsThresholds
                             ? (false)
                             : (params.filterDestructive && crush > 0.24f);
        if (oct)
        {
            auto quadFn = [&] (float x)
            {
                return destructOs2.process (x, [&] (float y) { return destructOs.process (y, distortFn); });
            };
            sampleL = destructOs3.process (sampleL, quadFn);
            sampleR = destructOs3.process (sampleR, quadFn);
        }
        else if (quad)
        {
            sampleL = destructOs2.process (sampleL, [&] (float x) { return destructOs.process (x, distortFn); });
            sampleR = destructOs2.process (sampleR, [&] (float x) { return destructOs.process (x, distortFn); });
        }
        else if (heavy)
        {
            sampleL = destructOs.process (sampleL, distortFn);
            sampleR = destructOs.process (sampleR, distortFn);
        }
        else
        {
            sampleL = distortFn (sampleL);
            sampleR = distortFn (sampleR);
        }

        const float noise = tape.nextNoiseSample (rng) * kVelocity;
        sampleL = tape.processTape (sampleL + noise * 0.25f);
        sampleR = tape.processTape (sampleR + noise * 0.25f);

        const float amp = ampEnv.process() * velAmp;
        mono[static_cast<std::size_t> (i)] = 0.5f * (sampleL + sampleR) * amp * params.voiceGain;
    }
    return mono;
}

} // namespace wave9090::test