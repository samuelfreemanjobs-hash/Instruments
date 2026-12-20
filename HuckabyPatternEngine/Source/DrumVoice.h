#pragma once

#include "SampleTypes.h"
#include <JuceHeader.h>

namespace huckaby
{

/** One-shot sample voice with de-click attack, soft tail, and band-limited repitch. */
class DrumVoice final
{
public:
    DrumVoice() = default;

    void setHostSampleRate(double sampleRate) noexcept
    {
        if (sampleRate > 0.0)
        {
            hostSampleRate = sampleRate;
            attackSampleCount = juce::jlimit(8, 256, static_cast<int>(sampleRate * 0.002));
            releaseSampleCount = juce::jlimit(4, 128, static_cast<int>(sampleRate * 0.00075));
        }
    }

    void trigger(std::shared_ptr<SampleData> sampleToPlay, float gain) noexcept
    {
        activeSample = std::move(sampleToPlay);
        playbackPosition = 0.0;
        velocityGain = gain;
        isPlaying = (activeSample != nullptr && activeSample->lengthInSamples > 1);
        attackSamplesRemaining = isPlaying ? attackSampleCount : 0;
        sourceFilterState.fill(0.0f);
        lastFilteredSourceIndex = -1;
        filteredRing.fill(0.0f);
    }

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                         int startSample,
                         int numSamples,
                         double blockHostSampleRate) noexcept
    {
        if (!isPlaying || activeSample == nullptr)
            return;

        if (blockHostSampleRate > 0.0 && std::abs(blockHostSampleRate - hostSampleRate) > 1.0e-6)
            setHostSampleRate(blockHostSampleRate);

        const int bufferLength = activeSample->lengthInSamples;
        const auto& srcBuffer = activeSample->buffer;
        const int numChannels = juce::jmin(outputBuffer.getNumChannels(), srcBuffer.getNumChannels());

        const double phaseIncrement = (hostSampleRate > 0.0 && activeSample->sampleRate > 0.0)
                                          ? (activeSample->sampleRate / hostSampleRate)
                                          : 1.0;
        const bool usePreAntiAlias = phaseIncrement > 1.02;
        const double sourceSampleRate = activeSample->sampleRate > 0.0 ? activeSample->sampleRate : hostSampleRate;
        const float preFilterCoeff = usePreAntiAlias
                                         ? onePoleCoeffForCutoff((hostSampleRate * 0.5) / phaseIncrement, sourceSampleRate)
                                         : 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const int currentIntPos = static_cast<int>(playbackPosition);
            if (currentIntPos >= bufferLength - 1)
            {
                isPlaying = false;
                activeSample.reset();
                break;
            }

            const double alpha = playbackPosition - static_cast<double>(currentIntPos);

            if (usePreAntiAlias)
                ensureFilteredThroughAllChannels(srcBuffer, numChannels, bufferLength, currentIntPos + 2, preFilterCoeff);

            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float* channelData = srcBuffer.getReadPointer(ch);
                const float interpolated = usePreAntiAlias
                                               ? catmullRomFilteredAt(channelData,
                                                                      bufferLength,
                                                                      ch,
                                                                      currentIntPos,
                                                                      alpha)
                                               : catmullRomAt(channelData, bufferLength, currentIntPos, alpha);

                const float env = attackGainForSample() * releaseGainForPosition(currentIntPos, bufferLength);
                outputBuffer.addSample(ch, startSample + i, interpolated * velocityGain * env);
            }

            if (attackSamplesRemaining > 0)
                --attackSamplesRemaining;

            playbackPosition += phaseIncrement;
        }
    }

    bool isActive() const noexcept { return isPlaying; }

private:
    static constexpr int kFilterRingSize = 8;

    static float onePoleCoeffForCutoff(double cutoffHz, double sampleRate) noexcept
    {
        const double nyquist = sampleRate * 0.5;
        const double fc = juce::jlimit(20.0, nyquist * 0.98, cutoffHz);
        return static_cast<float>(1.0 - std::exp(-juce::MathConstants<double>::twoPi * fc / sampleRate));
    }

    static float readClamped(const float* data, int length, int index) noexcept
    {
        return data[juce::jlimit(0, length - 1, index)];
    }

    void ensureFilteredThroughAllChannels(const juce::AudioBuffer<float>& src,
                                          int numChannels,
                                          int length,
                                          int maxSourceIndex,
                                          float coeff) noexcept
    {
        const int target = juce::jmin(maxSourceIndex, length - 1);
        while (lastFilteredSourceIndex < target)
        {
            ++lastFilteredSourceIndex;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float* data = src.getReadPointer(ch);
                const float in = readClamped(data, length, lastFilteredSourceIndex);
                float& state = sourceFilterState[static_cast<size_t>(ch)];
                state += coeff * (in - state);
                const auto ringIndex = static_cast<size_t>(lastFilteredSourceIndex & (kFilterRingSize - 1));
                filteredRing[static_cast<size_t>(ch) * kFilterRingSize + ringIndex] = state;
            }
        }
    }

    float filteredAt(int channel, int sourceIndex) const noexcept
    {
        const auto ringIndex = static_cast<size_t>(sourceIndex & (kFilterRingSize - 1));
        return filteredRing[static_cast<size_t>(channel) * kFilterRingSize + ringIndex];
    }

    float catmullRomFilteredAt(const float* data,
                               int length,
                               int channel,
                               int position,
                               double alpha) noexcept
    {
        juce::ignoreUnused(data, length);
        const float y0 = filteredAt(channel, position - 1);
        const float y1 = filteredAt(channel, position);
        const float y2 = filteredAt(channel, position + 1);
        const float y3 = filteredAt(channel, position + 2);

        const float t = static_cast<float>(alpha);
        const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c = -0.5f * y0 + 0.5f * y2;
        return ((a * t + b) * t + c) * t + y1;
    }

    static float catmullRomAt(const float* data, int length, int position, double alpha) noexcept
    {
        const float y0 = readClamped(data, length, position - 1);
        const float y1 = readClamped(data, length, position);
        const float y2 = readClamped(data, length, position + 1);
        const float y3 = readClamped(data, length, position + 2);

        const float t = static_cast<float>(alpha);
        const float a = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
        const float b = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c = -0.5f * y0 + 0.5f * y2;
        return ((a * t + b) * t + c) * t + y1;
    }

    float attackGainForSample() const noexcept
    {
        if (attackSamplesRemaining <= 0 || attackSampleCount <= 0)
            return 1.0f;

        const float done = 1.0f - static_cast<float>(attackSamplesRemaining)
                               / static_cast<float>(attackSampleCount);
        return std::sin(juce::MathConstants<float>::halfPi * juce::jlimit(0.0f, 1.0f, done));
    }

    float releaseGainForPosition(int currentIntPos, int bufferLength) const noexcept
    {
        const int samplesLeft = bufferLength - 1 - currentIntPos;
        if (samplesLeft >= releaseSampleCount || releaseSampleCount <= 0)
            return 1.0f;

        const float t = static_cast<float>(samplesLeft) / static_cast<float>(releaseSampleCount);
        return std::sin(juce::MathConstants<float>::halfPi * juce::jlimit(0.0f, 1.0f, t));
    }

    std::shared_ptr<SampleData> activeSample;
    double playbackPosition { 0.0 };
    double hostSampleRate { 48000.0 };
    float velocityGain { 1.0f };
    bool isPlaying { false };
    int attackSampleCount { 96 };
    int attackSamplesRemaining { 0 };
    int releaseSampleCount { 36 };
    int lastFilteredSourceIndex { -1 };
    std::array<float, 2> sourceFilterState {};
    std::array<float, 2 * kFilterRingSize> filteredRing {};
};

} // namespace huckaby