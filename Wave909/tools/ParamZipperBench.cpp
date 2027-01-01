#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{

float setCutoffNorm (Wave909AudioProcessor& proc, float norm) noexcept
{
    norm = std::clamp (norm, 0.0f, 1.0f);
    if (auto* p = proc.getApvts().getParameter (wave909::ParameterIDs::filterCutoff))
        p->setValueNotifyingHost (p->convertTo0to1 (norm));
  return norm;
}

float zipperMetricDb (const float* mono, int numSamples, int i0, int i1) noexcept
{
    float maxDiff = 0.0f;
    for (int i = std::max (1, i0); i < i1 && i < numSamples; ++i)
        maxDiff = std::max (maxDiff, std::abs (mono[i] - mono[i - 1]));

    if (maxDiff < 1.0e-9f)
        return -120.0f;
    return 20.0f * std::log10 (maxDiff);
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const double sampleRate = argc > 1 ? std::atof (argv[1]) : 48000.0;
    const juce::File wavOut = argc > 2 ? juce::File (argv[2]) : juce::File();
    constexpr int blockSize = 512;
    constexpr int totalSamples = 640;

    Wave909AudioProcessor proc;
    proc.prepareToPlay (sampleRate, blockSize);
    proc.applyFactoryPreset (5); // Haunted Keys — sustained pad for filter sweeps

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    std::vector<float> mono (static_cast<std::size_t> (totalSamples), 0.0f);

    for (int offset = 0; offset < totalSamples; offset += blockSize)
    {
        const int numThisBlock = std::min (blockSize, totalSamples - offset);
        buffer.setSize (2, numThisBlock, false, false, true);
        buffer.clear();
        midi.clear();

        if (offset == 0)
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 0);

        if (offset <= 64 && 64 < offset + numThisBlock)
            setCutoffNorm (proc, 0.92f);
        if (offset <= 300 && 300 < offset + numThisBlock)
            setCutoffNorm (proc, 0.18f);

        proc.processBlock (buffer, midi);

        for (int s = 0; s < numThisBlock; ++s)
        {
            const int idx = offset + s;
            mono[static_cast<std::size_t> (idx)] = 0.5f * (buffer.getSample (0, s) + buffer.getSample (1, s));
        }
    }

  // MIDI split block ends at 128; measure zipper glitches around automation edges.
    const float metric = zipperMetricDb (mono.data(), totalSamples, 52, 380);
    std::cout << "sample_rate_hz=" << sampleRate << '\n';
    std::cout << "param_zipper_max_step_dbfs=" << metric << '\n';

    if (wavOut != juce::File())
    {
        wavOut.getParentDirectory().createDirectory();
        juce::AudioBuffer<float> capture (1, totalSamples);
        for (int i = 0; i < totalSamples; ++i)
            capture.setSample (0, i, mono[static_cast<std::size_t> (i)]);

        juce::WavAudioFormat wav;
        if (auto stream = wavOut.createOutputStream())
        {
            std::unique_ptr<juce::AudioFormatWriter> writer (
                wav.createWriterFor (stream.release(), sampleRate, 1u, 24, {}, 0));
            if (writer != nullptr)
                writer->writeFromAudioSampleBuffer (capture, 0, totalSamples);
        }
    }
    return 0;
}