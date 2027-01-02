#include "DrumVoice.h"
#include "EliteMeasureCommon.h"

#include <cmath>
#include <iostream>

namespace
{

std::shared_ptr<huckaby::SampleData> makeStereoTone(double fileRate, float freqHz, int length)
{
    juce::AudioBuffer<float> buf(2, length);
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int i = 0; i < length; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(fileRate);
            const float pan = ch == 0 ? 0.85f : 0.55f;
            buf.setSample(ch, i, pan * std::sin(juce::MathConstants<float>::twoPi * freqHz * t));
        }
    }

    return std::make_shared<huckaby::SampleData>(std::move(buf), fileRate, "stereo_tone");
}

bool runMidBlockStealCase()
{
    constexpr double hostRate = 48000.0;
    constexpr int blockSize = 64;

    huckaby::DrumVoice voice;
    voice.setHostSampleRate(hostRate);
    voice.setStealFadeSampleCountForTest(17);

    const int monoLen = static_cast<int>(hostRate * 0.5);
    juce::AudioBuffer<float> monoBuf(1, monoLen);
    for (int i = 0; i < monoLen; ++i)
        monoBuf.setSample(0, i, 0.35f);
    auto mono = std::make_shared<huckaby::SampleData>(std::move(monoBuf), hostRate, "mono_dc");

    auto stereoHi =
        makeStereoTone(96000.0, 4400.0f, static_cast<int>(96000.0 * 0.25)); // repitch > 1.02

    voice.trigger(mono, 1.0f);

    juce::AudioBuffer<float> warm(2, blockSize);
    for (int b = 0; b < 2; ++b)
    {
        warm.clear();
        voice.renderNextBlock(warm, 0, blockSize, hostRate);
    }

    voice.trigger(stereoHi, 0.9f);

    juce::AudioBuffer<float> capture(2, blockSize * 4);
    capture.clear();
    int written = 0;
    while (written < capture.getNumSamples())
    {
        juce::AudioBuffer<float> block(2, blockSize);
        block.clear();
        voice.renderNextBlock(block, 0, blockSize, hostRate);
        const int chunk = juce::jmin(blockSize, capture.getNumSamples() - written);
        for (int ch = 0; ch < capture.getNumChannels(); ++ch)
            capture.copyFrom(ch, written, block, ch, 0, chunk);
        written += chunk;
    }

    float peak0 = 0.0f;
    float peak1 = 0.0f;
    float maxStep = 0.0f;
    for (int i = 0; i < capture.getNumSamples(); ++i)
    {
        const float x0 = capture.getSample(0, i);
        const float x1 = capture.getSample(1, i);
        if (!std::isfinite(x0) || !std::isfinite(x1))
        {
            std::cerr << "non-finite output at i=" << i << '\n';
            return false;
        }

        peak0 = juce::jmax(peak0, std::abs(x0));
        peak1 = juce::jmax(peak1, std::abs(x1));
        if (i > 0)
        {
            const float step = std::abs(capture.getSample(0, i) - capture.getSample(0, i - 1));
            maxStep = juce::jmax(maxStep, step);
        }
    }

    if (peak0 < 1.0e-4f || peak1 < 1.0e-4f)
    {
        std::cerr << "expected energy on both output channels after stereo steal, peaks="
                  << peak0 << ',' << peak1 << '\n';
        return false;
    }

    if (maxStep > 0.5f)
    {
        std::cerr << "excessive click at steal swap, maxStep=" << maxStep << '\n';
        return false;
    }

    return true;
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceSys;

    if (!runMidBlockStealCase())
        return 1;

    std::cout << "VoiceStealMidBlockTest passed\n";
    return 0;
}