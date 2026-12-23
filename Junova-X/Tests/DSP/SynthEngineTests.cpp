#include "DSP/SynthEngine.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

int runExpAdsrTests();

namespace
{
bool testChorusIiSidebandGuard() noexcept
{
    constexpr double sr = 44100.0;
    constexpr int note = 57;
    const float fundHz = 440.0f * std::pow (2.0f, (static_cast<float> (note) - 69.0f) / 12.0f);

    auto renderChorus = [&] (bool legacy, juce::AudioBuffer<float>& out) -> float
    {
        junovax::dsp::SynthEngine engine;
        engine.prepare (sr, 512);
        junovax::dsp::RuntimeParams p;
        p.chorusMode = 2;
        p.dcoSawOn = true;
        p.dcoPulseOn = true;
        p.dcoPwm = 60.0f;
        p.filterCutoff = 0.72f;
        p.filterRes = 0.12f;
        p.ampSustain = 0.85f;
        p.ampAttack = 0.003f;
        p.ampDecay = 0.25f;
        p.oversampleMode = 1;
        p.chorusHiss = true;
        p.measurementLegacyChorus = legacy;
        engine.setParams (p);
        engine.reset();

        const int total = static_cast<int> (sr * 2.5);
        out.setSize (2, total, false, true, true);
        out.clear();
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, note, static_cast<juce::uint8> (110)), 0);
        int written = 0;
        float peak = 0.0f;
        while (written < total)
        {
            const int n = std::min (512, total - written);
            block.setSize (2, n, false, false, true);
            juce::MidiBuffer mb;
            if (written == 0)
                mb = midi;
            engine.render (block, mb);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, written, block, ch, 0, n);
            peak = std::max (peak, engine.readAndResetPeak());
            written += n;
        }
        return peak;
    };

    juce::AudioBuffer<float> bufLegacy;
    juce::AudioBuffer<float> bufShip;
    const float peakLegacy = renderChorus (true, bufLegacy);
    const float peakShip = renderChorus (false, bufShip);
    const float ceiling = juce::Decibels::decibelsToGain (-0.5f);
    if (peakShip > ceiling + 0.01f || peakLegacy > ceiling + 0.01f)
    {
        std::cerr << "chorus peak over ceiling legacy=" << peakLegacy << " ship=" << peakShip << '\n';
        return false;
    }

    const int tail = static_cast<int> (sr * 1.5);
    const int offset = bufShip.getNumSamples() - tail;
    const int nfft = 8192;
    const int use = std::min (tail, nfft);
    auto bandEnergy = [&] (const juce::AudioBuffer<float>& buf) -> float
    {
        float fundMag = 0.0f;
        float bandMag = 0.0f;
        const int fundBin = juce::jmax (1, static_cast<int> (std::round (fundHz * static_cast<float> (use) / static_cast<float> (sr))));
        for (int k = 12; k < use / 2; ++k)
        {
            const float freq = static_cast<float> (k) * static_cast<float> (sr) / static_cast<float> (use);
            float re = 0.0f;
            float im = 0.0f;
            const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (use);
            for (int i = 0; i < use; ++i)
            {
                const float s = buf.getSample (0, offset + i);
                re += s * std::cos (omega * static_cast<float> (i));
                im -= s * std::sin (omega * static_cast<float> (i));
            }
            const float mag = re * re + im * im;
            if (k == fundBin)
                fundMag = mag;
            if (freq >= 5500.0f && freq < 10000.0f)
                bandMag += mag;
        }
        return bandMag / (fundMag + 1.0e-20f);
    };

    const float eLegacy = bandEnergy (bufLegacy);
    const float eShip = bandEnergy (bufShip);
    if (eShip >= eLegacy * 0.98f)
    {
        std::cerr << "chorus II sideband not improved legacy=" << eLegacy << " ship=" << eShip << '\n';
        return false;
    }
    return true;
}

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
    if (! testChorusIiSidebandGuard())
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