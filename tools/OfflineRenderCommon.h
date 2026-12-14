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

/** Write stereo float capture as 16-bit PCM WAV (reliable for CI/golden tooling). */
inline bool writeCaptureToWav (const juce::File& outFile,
                              const juce::AudioBuffer<float>& capture,
                              double sampleRate)
{
    outFile.getParentDirectory().createDirectory();

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::FileOutputStream> stream (outFile.createOutputStream());
    if (stream == nullptr)
        return false;

    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.get(), sampleRate, static_cast<unsigned int> (capture.getNumChannels()),
                             16, {}, 0));

    if (writer == nullptr)
        return false;

    stream.release();
    return writer->writeFromAudioSampleBuffer (capture, 0, capture.getNumSamples());
}

} // namespace instruments::offline