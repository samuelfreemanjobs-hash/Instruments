#pragma once

#include "SampleTypes.h"
#include <JuceHeader.h>
#include <array>
#include <cmath>

namespace huckaby
{

/** One-shot voice: de-click envelopes + Kaiser FIR band-limit before repitch interpolation. */
class DrumVoice final
{
public:
    DrumVoice() = default;

    void setHostSampleRate(double sampleRate) noexcept
    {
        if (sampleRate > 0.0)
        {
            hostSampleRate = sampleRate;
            attackSampleCount = juce::jlimit(8, 512, static_cast<int>(sampleRate * 0.0045));
            releaseSampleCount = juce::jlimit(4, 160, static_cast<int>(sampleRate * 0.001));
            stealFadeSampleCount = juce::jlimit(32, 192, static_cast<int>(sampleRate * 0.003));
        }
    }

    void trigger(std::shared_ptr<SampleData> sampleToPlay, float gain) noexcept
    {
        if (sampleToPlay == nullptr || sampleToPlay->lengthInSamples < 2)
        {
            isPlaying = false;
            activeSample.reset();
            pendingSample.reset();
            stealOutFadeSamplesRemaining = 0;
            return;
        }

        if (isPlaying && activeSample != nullptr)
        {
            pendingSample = std::move(sampleToPlay);
            pendingGain = gain;
            stealOutFadeSamplesRemaining = stealFadeSampleCount;
            return;
        }

        startVoicePlayback(std::move(sampleToPlay), gain);
    }

    void renderNextBlock(juce::AudioBuffer<float>& outputBuffer,
                         int startSample,
                         int numSamples,
                         double blockHostSampleRate) noexcept
    {
        if ((!isPlaying || activeSample == nullptr) && stealOutFadeSamplesRemaining <= 0
            && pendingSample == nullptr)
            return;

        if (blockHostSampleRate > 0.0 && std::abs(blockHostSampleRate - hostSampleRate) > 1.0e-6)
            setHostSampleRate(blockHostSampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            bool mainAlive = false;
            int currentIntPos = 0;
            double alpha = 0.0;
            int numChannels = 1;
            const juce::AudioBuffer<float>* mainBuffer = nullptr;
            int bufferLength = 0;
            double phaseIncrement = 1.0;

            auto refreshMainPlaybackContext = [&](bool primeAntiAlias) {
                mainAlive = isPlaying && activeSample != nullptr;
                mainBuffer = activeSample != nullptr ? &activeSample->buffer : nullptr;
                bufferLength = activeSample != nullptr ? activeSample->lengthInSamples : 0;
                numChannels = juce::jmin(
                    outputBuffer.getNumChannels(),
                    activeSample != nullptr ? activeSample->buffer.getNumChannels() : 1);
                phaseIncrement = repitchFactor;

                currentIntPos = 0;
                alpha = 0.0;
                if (!mainAlive || mainBuffer == nullptr)
                    return;

                currentIntPos = static_cast<int>(playbackPosition);
                if (currentIntPos >= bufferLength - 1)
                {
                    isPlaying = false;
                    activeSample.reset();
                    mainAlive = false;
                    mainBuffer = nullptr;
                    bufferLength = 0;
                    return;
                }

                alpha = playbackPosition - static_cast<double>(currentIntPos);
                if (primeAntiAlias && usePreAntiAlias)
                    ensureFilteredThroughAllChannels(*mainBuffer, numChannels, bufferLength, currentIntPos + 2);
            };

            refreshMainPlaybackContext(true);

            float stealEnv = 1.0f;
            if (stealOutFadeSamplesRemaining > 0)
            {
                const float fadeT = static_cast<float>(stealOutFadeSamplesRemaining)
                                    / static_cast<float>(juce::jmax(1, stealFadeSampleCount));
                stealEnv = std::sin(juce::MathConstants<float>::halfPi * juce::jlimit(0.0f, 1.0f, fadeT));
                --stealOutFadeSamplesRemaining;
                if (stealOutFadeSamplesRemaining <= 0 && pendingSample != nullptr)
                {
                    auto next = std::move(pendingSample);
                    const float nextGain = pendingGain;
                    pendingSample.reset();
                    startVoicePlayback(std::move(next), nextGain);
                    stealEnv = 1.0f;
                    refreshMainPlaybackContext(true);
                }
            }

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float out = 0.0f;
                if (mainAlive && mainBuffer != nullptr && currentIntPos < bufferLength - 1)
                {
                    const int chIdx = juce::jmin(ch, mainBuffer->getNumChannels() - 1);
                    const float* channelData = mainBuffer->getReadPointer(chIdx);
                    const bool inAttack = attackSamplesRemaining > 0;
                    float interpolated = 0.0f;
                    if (usePreAntiAlias)
                    {
                        interpolated = inAttack
                                           ? linearFilteredAt(chIdx, currentIntPos, alpha)
                                           : catmullRomFilteredAt(chIdx, currentIntPos, alpha);
                    }
                    else
                    {
                        interpolated = inAttack
                                           ? linearAt(channelData, bufferLength, currentIntPos, alpha)
                                           : catmullRomAt(channelData, bufferLength, currentIntPos, alpha);
                    }
                    const float env = attackGainForSample() * releaseGainForPosition(currentIntPos, bufferLength);
                    out = interpolated * velocityGain * env * stealEnv;
                }

                if (std::isfinite(out))
                    outputBuffer.addSample(ch, startSample + i, out);
            }

            if (attackSamplesRemaining > 0)
                --attackSamplesRemaining;

            if (mainAlive && currentIntPos < bufferLength - 1)
                playbackPosition += phaseIncrement;
        }
    }

    bool isActive() const noexcept
    {
        return isPlaying || stealOutFadeSamplesRemaining > 0 || pendingSample != nullptr;
    }

    /** Offline tests: shorten steal fade to force mid-block pending swaps. */
    void setStealFadeSampleCountForTest(int samples) noexcept
    {
        stealFadeSampleCount = juce::jmax(1, samples);
    }

private:
    static constexpr int kFirLen = 191;
    static constexpr int kFilterRingSize = 64;

    void startVoicePlayback(std::shared_ptr<SampleData> sampleToPlay, float gain) noexcept
    {
        activeSample = std::move(sampleToPlay);
        playbackPosition = 0.0;
        velocityGain = gain;
        isPlaying = (activeSample != nullptr && activeSample->lengthInSamples > 1);
        attackSamplesRemaining = isPlaying ? attackSampleCount : 0;

        lastFilteredSourceIndex = -1;
        filteredRing.fill(0.0f);
        for (auto& chDelay : firDelay)
            chDelay.fill(0.0f);

        repitchFactor = 1.0;
        usePreAntiAlias = false;
        if (isPlaying && hostSampleRate > 0.0 && activeSample->sampleRate > 0.0)
        {
            repitchFactor = activeSample->sampleRate / hostSampleRate;
            usePreAntiAlias = repitchFactor > 1.008;
            if (usePreAntiAlias)
            {
                const double cutoffHz = (hostSampleRate * 0.5) / repitchFactor;
                designKaiserLowpass(firTaps, activeSample->sampleRate, cutoffHz, 14.0);
                primeAntiAliasHistory(*activeSample);
            }
        }
    }

    void primeAntiAliasHistory(const SampleData& sample) noexcept
    {
        const int channels = juce::jmin(2, sample.buffer.getNumChannels());
        const int length = sample.lengthInSamples;
        const int primeThrough = juce::jmin(length - 1, kFirLen + 2);

        for (int idx = 0; idx <= primeThrough; ++idx)
        {
            for (int ch = 0; ch < channels; ++ch)
            {
                const float* data = sample.buffer.getReadPointer(ch);
                const float in = readClamped(data, length, idx);
                const float filtered = processFirSample(ch, in);
                const auto ringIndex = static_cast<size_t>(idx & (kFilterRingSize - 1));
                filteredRing[static_cast<size_t>(ch) * kFilterRingSize + ringIndex] = filtered;
            }

            lastFilteredSourceIndex = idx;
        }
    }

    static double besselI0(double x) noexcept
    {
        double sum = 1.0;
        double term = 1.0;
        const double xHalf = x * 0.5;
        for (int k = 1; k <= 24; ++k)
        {
            term *= (xHalf * xHalf) / static_cast<double>(k * k);
            sum += term;
        }

        return sum;
    }

    static void designKaiserLowpass(std::array<float, kFirLen>& taps,
                                  double sampleRate,
                                  double cutoffHz,
                                  double beta) noexcept
    {
        const int m = kFirLen - 1;
        const int half = m / 2;
        const double nyquist = sampleRate * 0.5;
        const double fc = juce::jlimit(40.0, nyquist * 0.95, cutoffHz);
        const double wc = juce::MathConstants<double>::twoPi * fc / sampleRate;
        const double denom = besselI0(beta);

        double tapSum = 0.0;
        for (int n = 0; n < kFirLen; ++n)
        {
            const int k = n - half;
            const double ratio = static_cast<double>(k) / static_cast<double>(half);
            const double windowArg = juce::jmax(0.0, 1.0 - ratio * ratio);
            const double window = besselI0(beta * std::sqrt(windowArg)) / denom;
            const double sinc = (k == 0) ? (wc / juce::MathConstants<double>::pi)
                                         : (std::sin(wc * static_cast<double>(k))
                                            / (juce::MathConstants<double>::pi * static_cast<double>(k)));

            const double tap = sinc * window;
            taps[static_cast<size_t>(n)] = static_cast<float>(tap);
            tapSum += tap;
        }

        if (tapSum > 1.0e-12)
        {
            for (auto& tap : taps)
                tap = static_cast<float>(static_cast<double>(tap) / tapSum);
        }
    }

    static float readClamped(const float* data, int length, int index) noexcept
    {
        return data[juce::jlimit(0, length - 1, index)];
    }

    float processFirSample(int channel, float input) noexcept
    {
        auto& delay = firDelay[static_cast<size_t>(channel)];
        for (int i = kFirLen - 1; i > 0; --i)
            delay[static_cast<size_t>(i)] = delay[static_cast<size_t>(i - 1)];
        delay[0] = input;

        float acc = 0.0f;
        for (int i = 0; i < kFirLen; ++i)
            acc += firTaps[static_cast<size_t>(i)] * delay[static_cast<size_t>(i)];

        return acc;
    }

    void ensureFilteredThroughAllChannels(const juce::AudioBuffer<float>& src,
                                        int numChannels,
                                        int length,
                                        int maxSourceIndex) noexcept
    {
        const int target = juce::jmin(maxSourceIndex, length - 1);
        while (lastFilteredSourceIndex < target)
        {
            ++lastFilteredSourceIndex;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float* data = src.getReadPointer(ch);
                const float in = readClamped(data, length, lastFilteredSourceIndex);
                const float filtered = processFirSample(ch, in);
                const auto ringIndex = static_cast<size_t>(lastFilteredSourceIndex & (kFilterRingSize - 1));
                filteredRing[static_cast<size_t>(ch) * kFilterRingSize + ringIndex] = filtered;
            }
        }
    }

    float filteredAt(int channel, int sourceIndex) const noexcept
    {
        if (sourceIndex < 0)
            return filteredAt(channel, 0);

        const auto ringIndex = static_cast<size_t>(sourceIndex & (kFilterRingSize - 1));
        return filteredRing[static_cast<size_t>(channel) * kFilterRingSize + ringIndex];
    }

    float linearFilteredAt(int channel, int position, double alpha) const noexcept
    {
        const float y1 = filteredAt(channel, position);
        const float y2 = filteredAt(channel, position + 1);
        const float t = static_cast<float>(alpha);
        return y1 + t * (y2 - y1);
    }

    float catmullRomFilteredAt(int channel, int position, double alpha) const noexcept
    {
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

    static float linearAt(const float* data, int length, int position, double alpha) noexcept
    {
        const float y1 = readClamped(data, length, position);
        const float y2 = readClamped(data, length, position + 1);
        const float t = static_cast<float>(alpha);
        return y1 + t * (y2 - y1);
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

    static float smoothstepZeroDerivEnds(float t) noexcept
    {
        const float x = juce::jlimit(0.0f, 1.0f, t);
        return x * x * (3.0f - 2.0f * x);
    }

    float attackGainForSample() const noexcept
    {
        if (attackSamplesRemaining <= 0 || attackSampleCount <= 0)
            return 1.0f;

        const float done = 1.0f - static_cast<float>(attackSamplesRemaining)
                               / static_cast<float>(attackSampleCount);
        return smoothstepZeroDerivEnds(done);
    }

    float releaseGainForPosition(int currentIntPos, int bufferLength) const noexcept
    {
        const int samplesLeft = bufferLength - 1 - currentIntPos;
        if (samplesLeft >= releaseSampleCount || releaseSampleCount <= 0)
            return 1.0f;

        const float t = static_cast<float>(samplesLeft) / static_cast<float>(releaseSampleCount);
        return smoothstepZeroDerivEnds(t);
    }

    std::shared_ptr<SampleData> activeSample;
    double playbackPosition { 0.0 };
    double hostSampleRate { 48000.0 };
    double repitchFactor { 1.0 };
    float velocityGain { 1.0f };
    bool isPlaying { false };
    bool usePreAntiAlias { false };
    int attackSampleCount { 96 };
    int attackSamplesRemaining { 0 };
    int releaseSampleCount { 36 };
    int stealFadeSampleCount { 72 };
    int stealOutFadeSamplesRemaining { 0 };
    float pendingGain { 1.0f };
    std::shared_ptr<SampleData> pendingSample;
    int lastFilteredSourceIndex { -1 };
    std::array<float, kFirLen> firTaps {};
    std::array<std::array<float, kFirLen>, 2> firDelay {};
    std::array<float, 2 * kFilterRingSize> filteredRing {};
};

} // namespace huckaby