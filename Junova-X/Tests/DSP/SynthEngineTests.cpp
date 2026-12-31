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

bool testReleaseTailRetriggerFilterAttack() noexcept
{
    junovax::dsp::SynthEngine engine;
    auto makeParams = [] (bool bug) -> junovax::dsp::RuntimeParams
    {
        junovax::dsp::RuntimeParams p;
        p.dcoSawOn = true;
        p.filterCutoff = 0.35f;
        p.filterRes = 0.62f;
        p.vcfEnv = 72.0f;
        p.filtAttack = 0.004f;
        p.filtDecay = 0.18f;
        p.filtSustain = 0.2f;
        p.filtRelease = 0.45f;
        p.ampAttack = 0.002f;
        p.ampDecay = 0.14f;
        p.ampSustain = 0.0f;
        p.ampRelease = 0.42f;
        p.voiceMode = 0;
        p.oversampleMode = 1;
        p.measurementLegacyPolyReleaseFiltBug = bug;
        return p;
    };

    const int total = static_cast<int> (44100.0 * 1.5);
    const int offSamples = static_cast<int> (0.11 * 44100.0);
    const int retrigSamples = static_cast<int> (0.22 * 44100.0);
    auto render = [&] (bool bug) -> juce::AudioBuffer<float>
    {
        engine.prepare (44100.0, 512);
        engine.setParams (makeParams (bug));
        engine.reset();
        juce::AudioBuffer<float> out (1, total);
        out.clear();
        juce::AudioBuffer<float> block (2, 512);
        int written = 0;
        while (written < total)
        {
            const int n = std::min (64, total - written);
            block.setSize (2, n, false, false, true);
            juce::MidiBuffer midi;
            if (written == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), 0);
            if (written <= offSamples && written + n > offSamples)
                midi.addEvent (juce::MidiMessage::noteOff (1, 60, 0.0f), offSamples - written);
            if (written <= retrigSamples && written + n > retrigSamples)
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), retrigSamples - written);
            engine.render (block, midi);
            out.copyFrom (0, written, block, 0, 0, n);
            written += n;
        }
        return out;
    };

    const auto bugBuf = render (true);
    const auto shipBuf = render (false);
    const int cropLen = total - retrigSamples;
    juce::AudioBuffer<float> bugCrop (1, cropLen);
    juce::AudioBuffer<float> shipCrop (1, cropLen);
    bugCrop.copyFrom (0, 0, bugBuf, 0, retrigSamples, cropLen);
    shipCrop.copyFrom (0, 0, shipBuf, 0, retrigSamples, cropLen);
    const float bugHf = hfBandRatio (bugCrop, 44100.0, 60, 1500.0f, 6000.0f);
    const float shipHf = hfBandRatio (shipCrop, 44100.0, 60, 1500.0f, 6000.0f);
    std::cout << "release_retrig_hf_ratio_bug=" << bugHf << " ship=" << shipHf << '\n';
    if (shipHf < bugHf * 1.15f)
    {
        std::cerr << "release-tail retrigger did not restore filter attack bug=" << bugHf << " ship=" << shipHf << '\n';
        return false;
    }
    return true;
}

bool testHpfBypassFadeCompletes() noexcept
{
    junovax::dsp::SynthEngine engine;
    engine.prepare (44100.0, 512);
    junovax::dsp::RuntimeParams p = {};
    p.dcoSawOn = true;
    p.dcoNoise = 18.0f;
    p.filterCutoff = 0.7f;
    p.hpfMode = 3;
    p.oversampleMode = 1;

    const int total = static_cast<int> (44100.0 * 1.2);
    const int step = static_cast<int> (0.5 * 44100.0);
    juce::AudioBuffer<float> legacy (1, total);
    juce::AudioBuffer<float> ship (1, total);
    legacy.clear();
    ship.clear();
    juce::AudioBuffer<float> block (2, 64);
    juce::MidiBuffer noteOn;
    noteOn.addEvent (juce::MidiMessage::noteOn (1, 48, static_cast<juce::uint8> (110)), 0);

    auto run = [&] (bool legacyBypass, juce::AudioBuffer<float>& out)
    {
        junovax::dsp::RuntimeParams rp = p;
        rp.measurementLegacyHpfBypassSnap = legacyBypass;
        engine.setParams (rp);
        engine.reset();
        int written = 0;
        while (written < total)
        {
            const int n = 64;
            const double t = static_cast<double> (written) / 44100.0;
            rp.hpfMode = (t >= 0.5) ? 0 : 3;
            engine.setParams (rp);
            block.setSize (2, n, false, false, true);
            juce::MidiBuffer mb;
            if (written == 0)
                mb = noteOn;
            engine.render (block, mb);
            out.copyFrom (0, written, block, 0, 0, n);
            written += n;
        }
    };
    run (true, legacy);
    run (false, ship);

    float legacySlew = 0.0f;
    float shipSlew = 0.0f;
    const int i0 = step;
    const int win = static_cast<int> (0.0022 * 44100.0);
    auto slew = [&] (const juce::AudioBuffer<float>& buf) -> float
    {
        float body = 0.0f;
        for (int i = i0 + win / 2; i < i0 + win; ++i)
            body = std::max (body, std::abs (buf.getSample (0, i)));
        float md = 0.0f;
        float prev = buf.getSample (0, i0);
        for (int i = 1; i < win; ++i)
        {
            const float s = buf.getSample (0, i0 + i);
            md = std::max (md, std::abs (s - prev));
            prev = s;
        }
        return 20.0f * std::log10 ((md / (body + 1.0e-9f)) + 1.0e-12f);
    };
    legacySlew = slew (legacy);
    shipSlew = slew (ship);
    std::cout << "hpf_bypass_slew_legacy_db=" << legacySlew << " ship_db=" << shipSlew << '\n';
    if (shipSlew >= legacySlew - 0.25f)
    {
        std::cerr << "HPF bypass fade did not improve slew legacy=" << legacySlew << " ship=" << shipSlew << '\n';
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
    if (! testReleaseTailRetriggerFilterAttack())
        return EXIT_FAILURE;
    if (! testHpfBypassFadeCompletes())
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