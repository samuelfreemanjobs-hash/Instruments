#pragma once

#include "Engine/VoiceManager.h"
#include "Engine/SynthParams.h"

namespace pluggva::engine
{

class SynthEngine final
{
public:
    void prepare (double sampleRate, int /*samplesPerBlock*/) noexcept
    {
        voices_.prepare (sampleRate);
    }

    void reset() noexcept
    {
        voices_.reset();
    }

    void setParams (const SynthParams& p) noexcept
    {
        voices_.setParams (p);
    }

    void setLegacyStealForMeasurement (bool enabled) noexcept
    {
        voices_.setLegacyStealForMeasurement (enabled);
    }

    void setPass4UnisonOscForMeasurement (bool enabled) noexcept
    {
        voices_.setPass4UnisonOscForMeasurement (enabled);
    }

    void setPass5SquareUnisonBaselineForMeasurement (bool enabled) noexcept
    {
        voices_.setPass5SquareUnisonBaselineForMeasurement (enabled);
    }

    void noteOn (int note, float velocity) noexcept
    {
        voices_.noteOn (note, velocity);
    }

    void noteOff (int note) noexcept
    {
        voices_.noteOff (note);
    }

    void render (float* outL, float* outR, int numSamples) noexcept
    {
        voices_.render (outL, outR, numSamples);
    }

private:
    VoiceManager voices_{};
};

} // namespace pluggva::engine
