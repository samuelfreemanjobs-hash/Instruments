#include "DSP/SynthEngine.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

int runExpAdsrTests();

namespace
{
bool testRapidSameNoteSixteenthPeaks() noexcept
{
    junovax::dsp::SynthEngine engine;
    engine.prepare (44100.0, 512);
    junovax::dsp::RuntimeParams p;
    p.dcoSawOn = true;
    p.dcoPulseOn = false;
    p.dcoSubOn = false;
    p.filterCutoff = 0.55f;
    p.filterRes = 0.35f;
    p.ampAttack = 0.0015f;
    p.ampDecay = 0.11f;
    p.ampSustain = 0.45f;
    p.ampRelease = 0.2f;
    p.measurementLegacyAmpRetrigger = false;
    engine.setParams (p);
    engine.reset();

    const int total = static_cast<int> (44100.0 * 1.6);
    juce::AudioBuffer<float> out (1, total);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    const int period = static_cast<int> (44100.0 * 0.08);
    int written = 0;
    while (written < total)
    {
        juce::MidiBuffer midi;
        const int n = std::min (512, total - written);
        for (int off = 0; off < n; off += period)
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), off);
        block.setSize (2, n, false, false, true);
        engine.render (block, midi);
        out.copyFrom (0, written, block, 0, 0, n);
        written += n;
    }

    const auto* data = out.getReadPointer (0);
    float body = 0.0f;
    for (int i = period; i < total; ++i)
        body = std::max (body, std::abs (data[i]));
    if (body < 0.01f)
    {
        std::cerr << "sixteenth test silent\n";
        return false;
    }

    int weakHits = 0;
    constexpr int hitsToCheck = 12;
    for (int k = 2; k < hitsToCheck + 2; ++k)
    {
        const int i0 = k * period;
        float localPeak = 0.0f;
        for (int j = 0; j < period / 4 && i0 + j < total; ++j)
            localPeak = std::max (localPeak, std::abs (data[i0 + j]));
        if (localPeak < body * 0.35f)
            ++weakHits;
    }
    if (weakHits > 1)
    {
        std::cerr << "rapid 16th lost too many attacks: weakHits=" << weakHits << " body=" << body << '\n';
        return false;
    }
    return true;
}
} // namespace

int main()
{
    if (runExpAdsrTests() != EXIT_SUCCESS)
        return EXIT_FAILURE;
    if (! testRapidSameNoteSixteenthPeaks())
        return EXIT_FAILURE;
    junovax::dsp::SynthEngine engine;
    engine.prepare (48000.0, 512);
    junovax::dsp::RuntimeParams p;
    p.filterCutoff = 0.55f;
    p.filterRes = 0.2f;
    p.dcoSawOn = true;
    p.dcoPulseOn = true;
    engine.setParams (p);

    juce::AudioBuffer<float> buffer (2, 4096);
    buffer.clear();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), 0);

    engine.render (buffer, midi);

    double sum = 0.0;
    double sumSq = 0.0;
    const auto* data = buffer.getReadPointer (0);
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        sum += data[i];
        sumSq += static_cast<double> (data[i]) * static_cast<double> (data[i]);
    }
    const double mean = sum / static_cast<double> (buffer.getNumSamples());
    if (std::abs (mean) > 0.02)
    {
        std::cerr << "DC offset too high: " << mean << '\n';
        return EXIT_FAILURE;
    }

    const float peak = engine.readAndResetPeak();
    if (peak > juce::Decibels::decibelsToGain (-0.5f) + 0.01f)
    {
        std::cerr << "Peak exceeds -0.5 dBFS: " << peak << '\n';
        return EXIT_FAILURE;
    }

    if (peak < 0.001f)
    {
        std::cerr << "Silent render\n";
        return EXIT_FAILURE;
    }

    std::cout << "SynthEngineTests OK\n";
    return EXIT_SUCCESS;
}