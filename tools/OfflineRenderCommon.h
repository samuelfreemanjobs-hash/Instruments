#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>

namespace instruments::offline
{

inline void prepareProcessorForOffline (juce::AudioProcessor& processor, double sampleRate, int blockSize)
{
    processor.setNonRealtime (true);
    processor.setPlayConfigDetails (2, 0, sampleRate, blockSize);
    processor.enableAllBuses();
    processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);
}

/** Scale buffer so peak does not exceed -0.5 dBFS (per channel, stereo-linked). */
inline void applyPeakCeiling (juce::AudioBuffer<float>& buffer, float ceilingDbfs = -0.5f) noexcept
{
    const float ceilingLin = juce::Decibels::decibelsToGain (ceilingDbfs);
    float peak = 0.0f;
    const int n = buffer.getNumSamples();
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        for (int i = 0; i < n; ++i)
            peak = std::max (peak, std::abs (buffer.getSample (ch, i)));
    }

    if (peak <= ceilingLin || peak < 1.0e-12f)
        return;

    const float gain = ceilingLin / peak;
    buffer.applyGain (gain);
}

inline void appendBlockToCapture (juce::AudioBuffer<float>& capture,
                                   int offset,
                                   const juce::AudioBuffer<float>& block,
                                   int numSamples) noexcept
{
    const int channels = std::min (capture.getNumChannels(), block.getNumChannels());
    for (int ch = 0; ch < channels; ++ch)
    {
        for (int i = 0; i < numSamples; ++i)
            capture.setSample (ch, offset + i, block.getSample (ch, i));
    }
}

/** Write stereo float capture as 16-bit PCM WAV (reliable for CI/golden tooling). */
inline bool writeCaptureToWav (const juce::File& outFile,
                              const juce::AudioBuffer<float>& capture,
                              double sampleRate)
{
    outFile.getParentDirectory().createDirectory();
    if (capture.getNumSamples() <= 0 || capture.getNumChannels() <= 0)
        return false;

    float peak = 0.0f;
    for (int ch = 0; ch < capture.getNumChannels(); ++ch)
        for (int i = 0; i < capture.getNumSamples(); ++i)
            peak = std::max (peak, std::abs (capture.getSample (ch, i)));
    if (peak < 1.0e-9f)
        return false;

    if (outFile.existsAsFile())
        outFile.deleteFile();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (outFile.createOutputStream());
    if (stream == nullptr)
        return false;

    const auto options = juce::AudioFormatWriterOptions{}
                             .withSampleRate (sampleRate)
                             .withNumChannels (capture.getNumChannels())
                             .withBitsPerSample (16)
                             .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::integral);

    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream, options));
    if (writer == nullptr)
        return false;

    const bool ok = writer->writeFromAudioSampleBuffer (capture, 0, capture.getNumSamples());
    writer.reset();
    return ok;
}

} // namespace instruments::offline