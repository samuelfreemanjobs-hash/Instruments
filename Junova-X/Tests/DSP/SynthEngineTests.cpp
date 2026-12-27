#include "DSP/SynthEngine.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

int runExpAdsrTests();

namespace
{
auto hfBandRatio (const juce::AudioBuffer<float>& buf, double sampleRate, int note, float loHz, float hiHz) noexcept -> float
{
    const float fundHz = 440.0f * std::pow (2.0f, (static_cast<float> (note) - 69.0f) / 12.0f);
    const int tail = static_cast<int> (sampleRate * 1.5);
    const int offset = juce::jmax (0, buf.getNumSamples() - tail);
    const int use = juce::jmin (tail, 8192);
    float fundMag = 0.0f;
    float bandMag = 0.0f;
    const int fundBin = juce::jmax (1, static_cast<int> (std::round (fundHz * static_cast<float> (use) / static_cast<float> (sampleRate))));
    for (int k = 12; k < use / 2; ++k)
    {
        const float freq = static_cast<float> (k) * static_cast<float> (sampleRate) / static_cast<float> (use);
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
        if (freq >= loHz && freq < hiHz)
            bandMag += mag;
    }
    return bandMag / (fundMag + 1.0e-20f);
}

bool renderChorusFixture (double sampleRate,
                          int chorusMode,
                          int note,
                          bool legacy,
                          juce::AudioBuffer<float>& out) noexcept
{
    junovax::dsp::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    junovax::dsp::RuntimeParams p;
    p.chorusMode = chorusMode;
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

    const int total = static_cast<int> (sampleRate * 2.5);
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
    const float ceiling = juce::Decibels::decibelsToGain (-0.5f);
    return peak <= ceiling + 0.01f;
}

bool testChorusEliteGuards() noexcept
{
    constexpr int note = 57;
    juce::AudioBuffer<float> bufLegacy;
    juce::AudioBuffer<float> bufShip;

    if (! renderChorusFixture (44100.0, 2, note, true, bufLegacy)
        || ! renderChorusFixture (44100.0, 2, note, false, bufShip))
    {
        std::cerr << "chorus II peak exceeds -0.5 dBFS\n";
        return false;
    }
    const float e441Legacy = hfBandRatio (bufLegacy, 44100.0, note, 5500.0f, 10000.0f);
    const float e441Ship = hfBandRatio (bufShip, 44100.0, note, 5500.0f, 10000.0f);
    if (e441Ship > e441Legacy * 1.02f)
    {
        std::cerr << "chorus II @44.1k worse than #218 baseline legacy=" << e441Legacy << " ship=" << e441Ship << '\n';
        return false;
    }

    if (! renderChorusFixture (44100.0, 3, note, true, bufLegacy)
        || ! renderChorusFixture (44100.0, 3, note, false, bufShip))
    {
        std::cerr << "chorus I+II peak exceeds -0.5 dBFS\n";
        return false;
    }
    const float e3HiLegacy = hfBandRatio (bufLegacy, 44100.0, note, 5500.0f, 10000.0f);
    const float e3HiShip = hfBandRatio (bufShip, 44100.0, note, 5500.0f, 10000.0f);
    if (e3HiShip > e3HiLegacy * 1.02f)
    {
        std::cerr << "chorus I+II @44.1k HF worse than #218 legacy=" << e3HiLegacy << " ship=" << e3HiShip << '\n';
        return false;
    }
    const float e3MidLegacy = hfBandRatio (bufLegacy, 44100.0, note, 2500.0f, 5500.0f);
    const float e3MidShip = hfBandRatio (bufShip, 44100.0, note, 2500.0f, 5500.0f);
    if (e3MidShip >= e3MidLegacy * 0.98f)
    {
        std::cerr << "chorus I+II intermod not improved legacy=" << e3MidLegacy << " ship=" << e3MidShip << '\n';
        return false;
    }

    if (! renderChorusFixture (48000.0, 2, note, true, bufLegacy)
        || ! renderChorusFixture (48000.0, 2, note, false, bufShip))
    {
        std::cerr << "chorus II @48k peak exceeds ceiling\n";
        return false;
    }
    const float e48Legacy = hfBandRatio (bufLegacy, 48000.0, note, 5500.0f, 10000.0f);
    const float e48Ship = hfBandRatio (bufShip, 48000.0, note, 5500.0f, 10000.0f);
    if (e48Ship > e48Legacy * 1.02f)
    {
        std::cerr << "chorus II @48k HF worse than #218 legacy=" << e48Legacy << " ship=" << e48Ship << '\n';
        return false;
    }

    if (! renderChorusFixture (96000.0, 2, note, true, bufLegacy)
        || ! renderChorusFixture (96000.0, 2, note, false, bufShip))
    {
        std::cerr << "chorus II @96k peak exceeds ceiling\n";
        return false;
    }
    const float e96Legacy = hfBandRatio (bufLegacy, 96000.0, note, 5500.0f, 12000.0f);
    const float e96Ship = hfBandRatio (bufShip, 96000.0, note, 5500.0f, 12000.0f);
    if (e96Ship >= e96Legacy * 0.98f)
    {
        std::cerr << "chorus II @96k HF not improved legacy=" << e96Legacy << " ship=" << e96Ship << '\n';
        return false;
    }
    return true;
}

bool testLegatoChokeParamsChangeAudio() noexcept
{
    junovax::dsp::SynthEngine engine;
    engine.prepare (44100.0, 512);
    auto makeParams = []() -> junovax::dsp::RuntimeParams
    {
        junovax::dsp::RuntimeParams p;
        p.dcoSawOn = true;
        p.dcoPulseOn = false;
        p.filterCutoff = 0.5f;
        p.filterRes = 0.55f;
        p.ampAttack = 0.0015f;
        p.ampDecay = 0.16f;
        p.ampSustain = 0.0f;
        p.ampRelease = 0.28f;
        p.oversampleMode = 2;
        return p;
    };

    const int total = static_cast<int> (44100.0 * 2.0);
    auto render = [&] (bool legacyChoke) -> juce::AudioBuffer<float>
    {
        junovax::dsp::RuntimeParams p = makeParams();
        p.measurementLegacyLegatoAmpPunch = legacyChoke;
        p.measurementLegacyFiltLegatoRetrig = legacyChoke;
        engine.setParams (p);
        engine.reset();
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
        return out;
    };

    const juce::AudioBuffer<float> ship = render (false);
    const juce::AudioBuffer<float> legacy = render (true);
    float maxDiff = 0.0f;
    for (int i = 0; i < total; ++i)
        maxDiff = std::max (maxDiff, std::abs (ship.getSample (0, i) - legacy.getSample (0, i)));
    std::cout << "legato_choke_render_max_diff=" << maxDiff << '\n';
    if (maxDiff < 1.0e-4f)
    {
        std::cerr << "legato choke flags did not change render maxDiff=" << maxDiff << '\n';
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
    if (! testLegatoChokeParamsChangeAudio())
        return EXIT_FAILURE;
    if (! testRapidSameNoteSixteenthPeaks())
        return EXIT_FAILURE;
    if (! testChorusEliteGuards())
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