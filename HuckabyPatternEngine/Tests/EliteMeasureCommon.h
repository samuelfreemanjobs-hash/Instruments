#pragma once

#include "PluginProcessor.h"
#include <JuceHeader.h>
#include <cmath>
#include <memory>
#include <vector>

namespace huckaby::measure
{

inline void setParamNormalized(huckaby::HuckabyAudioProcessor& processor, const char* id, float norm)
{
    if (auto* p = processor.getApvts().getParameter(id))
        p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, norm));
}

/** Fund + HF partial for 2× repitch alias harness (14 kHz output fund @ 96k→48k). */
inline std::shared_ptr<huckaby::SampleData> makeRepitchAliasProbe(double sampleRate,
                                                                 float fundHz,
                                                                 float hfHz,
                                                                 float peak = 0.9f)
{
    constexpr int length = 8192;
    juce::AudioBuffer<float> buf(1, length);
    buf.clear();

    for (int i = 0; i < length; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float env = std::exp(-t * 28.0f);
        const float tone = std::sin(juce::MathConstants<float>::twoPi * fundHz * t)
                         + 0.72f * std::sin(juce::MathConstants<float>::twoPi * hfHz * t);
        buf.setSample(0, i, peak * env * tone);
    }

    return std::make_shared<huckaby::SampleData>(std::move(buf), sampleRate, "alias_probe");
}

inline std::shared_ptr<huckaby::SampleData> makeSineClick(double sampleRate, float freqHz, float peak = 0.9f)
{
    constexpr int length = 4096;
    juce::AudioBuffer<float> buf(1, length);
    buf.clear();

    for (int i = 0; i < length; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float env = std::exp(-t * 35.0f);
        buf.setSample(0, i, peak * env * std::sin(juce::MathConstants<float>::twoPi * freqHz * t));
    }

    return std::make_shared<huckaby::SampleData>(std::move(buf), sampleRate, "measure_click");
}

/** Sustained tone for voice-steal polyphony harness (~1 s @ 48 kHz). */
inline std::shared_ptr<huckaby::SampleData> makeSustainedTone(double sampleRate,
                                                            float freqHz,
                                                            float peak = 0.75f)
{
    const int length = static_cast<int>(sampleRate * 1.05);
    juce::AudioBuffer<float> buf(1, length);
    buf.clear();

    for (int i = 0; i < length; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(sampleRate);
        const float env = 0.98f;
        buf.setSample(0, i, peak * env * std::sin(juce::MathConstants<float>::twoPi * freqHz * t));
    }

    return std::make_shared<huckaby::SampleData>(std::move(buf), sampleRate, "sustained_tone");
}

inline std::shared_ptr<huckaby::SampleData> makeDcHold(double sampleRate, float level, double seconds = 1.0)
{
    const int length = juce::jmax(64, static_cast<int>(sampleRate * seconds));
    juce::AudioBuffer<float> buf(1, length);
    for (int i = 0; i < length; ++i)
        buf.setSample(0, i, level);
    return std::make_shared<huckaby::SampleData>(std::move(buf), sampleRate, "dc_hold");
}

inline std::shared_ptr<huckaby::SampleData> makeImpulseLike(double sampleRate)
{
    constexpr int length = 512;
    juce::AudioBuffer<float> buf(1, length);
    buf.clear();
    buf.setSample(0, 0, 1.0f);
    for (int i = 1; i < length; ++i)
        buf.setSample(0, i, 0.0f);
    return std::make_shared<huckaby::SampleData>(std::move(buf), sampleRate, "impulse");
}

class MockHostPlayHead final : public juce::AudioPlayHead
{
public:
    void set(double bpmIn, int64_t timeInSamplesIn, bool playingIn)
    {
        bpm = bpmIn;
        timeInSamples = timeInSamplesIn;
        playing = playingIn;
    }

    void advance(int numSamples)
    {
        if (playing)
            timeInSamples += numSamples;
    }

    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override
    {
        juce::AudioPlayHead::PositionInfo info;
        info.setBpm(bpm);
        info.setIsPlaying(playing);
        info.setTimeInSamples(timeInSamples);
        return info;
    }

private:
    double bpm { 120.0 };
    int64_t timeInSamples { 0 };
    bool playing { true };
};

struct OnsetHit final
{
    int64_t sampleIndex { 0 };
    float peak { 0.0f };
};

inline std::vector<OnsetHit> detectOnsets(const juce::AudioBuffer<float>& mono,
                                          int64_t sampleOffset,
                                          float threshold)
{
    std::vector<OnsetHit> hits;
    const float* data = mono.getReadPointer(0);
    const int n = mono.getNumSamples();

    int lastHit = -100000;
    for (int i = 1; i < n; ++i)
    {
        const float deriv = std::abs(data[i]) - std::abs(data[i - 1]);
        if (deriv > threshold && std::abs(data[i]) > threshold * 0.5f)
        {
            if (i - lastHit > 64)
            {
                hits.push_back({ sampleOffset + i, std::abs(data[i]) });
                lastHit = i;
            }
        }
    }

    return hits;
}

} // namespace huckaby::measure