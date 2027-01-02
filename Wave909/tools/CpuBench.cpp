#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;
    constexpr int renderSeconds = 3;
    constexpr int totalSamples = static_cast<int> (sampleRate * renderSeconds);

    std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
    processor->prepareToPlay (sampleRate, blockSize);
    processor->setCurrentProgram (6); // metallic — busy DSP

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    const int notes[] = { 36, 43, 48, 55, 60, 67, 72, 79, 84, 91, 96, 36, 48, 60, 72, 84 };
    for (int n : notes)
        midi.addEvent (juce::MidiMessage::noteOn (1, n, static_cast<juce::uint8> (100)), 0);

    float peak = 0.0f;
    const auto t0 = std::chrono::steady_clock::now();
    for (int offset = 0; offset < totalSamples; offset += blockSize)
    {
        buffer.clear();
        processor->processBlock (buffer, midi);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int s = 0; s < buffer.getNumSamples(); ++s)
                peak = std::max (peak, std::abs (buffer.getSample (ch, s)));
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double wallSec = std::chrono::duration<double> (t1 - t0).count();
    const double audioSec = static_cast<double> (totalSamples) / sampleRate;
    const double cpuPct = 100.0 * (wallSec / audioSec);

    std::printf ("render_audio_sec=%.3f wall_sec=%.3f voices=16 program=6 peak=%.6f\n", audioSec, wallSec, peak);
    std::printf ("cpu_pct_one_instance=%.2f\n", cpuPct);
    return 0;
}