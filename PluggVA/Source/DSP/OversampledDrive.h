#pragma once

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace pluggva::dsp
{

/** Tanh drive with pitch-aware 2×/4× JUCE half-band FIR oversampling + ADAA-1. */
class OversampledDrive final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;

        os2x_ = std::make_unique<juce::dsp::Oversampling<float>> (
            1, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
        os4x_ = std::make_unique<juce::dsp::Oversampling<float>> (
            1, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);

        os2x_->initProcessing (1);
        os4x_->initProcessing (1);
        reset();
    }

    void reset() noexcept
    {
        if (os2x_)
            os2x_->reset();
        if (os4x_)
            os4x_->reset();
        scratch2x_.fill (0.0f);
        scratch4x_.fill (0.0f);
        adaaPrevIn_ = 0.0f;
        pass173Hold_ = 0.0f;
        peakFundamentalHz_ = 20.0f;
    }

    void setFundamentalHz (float hz) noexcept
    {
        fundamentalHz_ = std::max (20.0f, hz);
        peakFundamentalHz_ = std::max (peakFundamentalHz_, fundamentalHz_);
    }

    float process (float input, float driveNorm) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        if (driveNorm <= 0.0f)
            return input;

        if (! os2x_ || ! os4x_)
            return legacyProcess (input, driveNorm);

        const bool use4x = chooseOversampleFactor (driveNorm) >= 4;
        const float g = shapingGain (driveNorm);
        const float norm = shapingNorm (driveNorm);

        const float y2 = runOsPath (*os2x_, scratch2x_, input, g, norm);
        const float y4 = runOsPath (*os4x_, scratch4x_, input, g, norm);
        return use4x ? y4 : y2;
    }

    float pass173Process (float input, float driveNorm) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        if (driveNorm <= 0.0f)
            return input;

        const float g = shapingGain (driveNorm);
        const float norm = shapingNorm (driveNorm);

        const float up0 = input;
        const float up1 = 0.5f * (input + pass173Hold_);
        pass173Hold_ = input;

        const auto shape = [&] (float x) noexcept {
            return std::tanh (x * g) * norm;
        };

        return 0.5f * (shape (up0) + shape (up1));
    }

    static float legacyProcess (float input, float driveNorm) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        if (driveNorm <= 0.0f)
            return input;

        const float g = shapingGain (driveNorm);
        return std::tanh (input * g) / std::tanh (g);
    }

    static float shapingGain (float driveNorm) noexcept
    {
        driveNorm = std::clamp (driveNorm, 0.0f, 1.0f);
        return 1.0f + driveNorm * 6.0f;
    }

    static float shapingNorm (float driveNorm) noexcept
    {
        return 1.0f / std::tanh (shapingGain (driveNorm));
    }

private:
    static float runOsPath (juce::dsp::Oversampling<float>& os, std::array<float, 8>& scratch,
                            float input, float g, float norm) noexcept
    {
        scratch[0] = input;
        float* channelPtrs[1] = { scratch.data() };
        juce::dsp::AudioBlock<float> block (channelPtrs, 1, 1);
        juce::dsp::AudioBlock<const float> constBlock (block);

        auto upBlock = os.processSamplesUp (constBlock);
        for (size_t i = 0; i < upBlock.getNumSamples(); ++i)
        {
            const float x = upBlock.getSample (0, i);
            upBlock.setSample (0, i, std::tanh (g * x) * norm);
        }
        os.processSamplesDown (block);
        return scratch[0];
    }

    int chooseOversampleFactor (float driveNorm) const noexcept
    {
        if (driveNorm < 0.12f)
            return 2;
        if (peakFundamentalHz_ >= 260.0f && driveNorm >= 0.45f)
            return 4;
        if (peakFundamentalHz_ >= 420.0f && driveNorm >= 0.25f)
            return 4;
        return 2;
    }

    static float adaaTanhIncrement (float x0, float x1, float g, float norm) noexcept
    {
        const auto F = [&] (float t) noexcept {
            return (std::log (std::cosh (g * t) + 1.0e-12f) / g) * norm;
        };
        const float dx = x1 - x0;
        if (std::abs (dx) < 1.0e-7f)
            return std::tanh (g * x1) * norm;
        return (F (x1) - F (x0)) / dx;
    }

    double sampleRate_ = 44100.0;
    float fundamentalHz_ = 440.0f;
    float peakFundamentalHz_ = 20.0f;
    std::unique_ptr<juce::dsp::Oversampling<float>> os2x_;
    std::unique_ptr<juce::dsp::Oversampling<float>> os4x_;
    std::array<float, 8> scratch2x_{};
    std::array<float, 8> scratch4x_{};
    float adaaPrevIn_ = 0.0f;
    float pass173Hold_ = 0.0f;
};

} // namespace pluggva::dsp