#include "DSP/SynthEngine.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{
float midiNoteToHz (int note) noexcept
{
    return 440.0f * std::pow (2.0f, (static_cast<float> (note) - 69.0f) / 12.0f);
}

void render (junovax::dsp::SynthEngine& engine,
             junovax::dsp::RuntimeParams params,
             const juce::MidiBuffer& midi,
             double sampleRate,
             int totalSamples,
             juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();
    out.setSize (2, totalSamples, false, true, true);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    int written = 0;
    while (written < totalSamples)
    {
        const int n = std::min (512, totalSamples - written);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer mb;
        for (const auto meta : midi)
        {
            const int when = meta.samplePosition;
            if (when >= written && when < written + n)
                mb.addEvent (meta.getMessage(), when - written);
        }
        engine.render (block, mb);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

double bandRms (const juce::AudioBuffer<float>& buf, double sampleRate, float loHz, float hiHz) noexcept
{
    const int n = buf.getNumSamples();
    const int use = juce::jmin (n, juce::jmin (16384, static_cast<int> (sampleRate * 1.5)));
    const int offset = juce::jmax (0, n - use);
    std::vector<float> win (static_cast<std::size_t> (use), 0.0f);
    for (int i = 0; i < use; ++i)
        win[static_cast<std::size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i)
                                                                           / static_cast<float> (use - 1));
    double sum = 0.0;
    int bins = 0;
    for (int k = 1; k < use / 2; ++k)
    {
        const float freq = static_cast<float> (k) * static_cast<float> (sampleRate) / static_cast<float> (use);
        if (freq < loHz || freq >= hiHz)
            continue;
        float re = 0.0f;
        float im = 0.0f;
        const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (use);
        for (int i = 0; i < use; ++i)
        {
            const float s = buf.getSample (0, offset + i) * win[static_cast<std::size_t> (i)];
            re += s * std::cos (omega * static_cast<float> (i));
            im -= s * std::sin (omega * static_cast<float> (i));
        }
        sum += static_cast<double> (re * re + im * im);
        ++bins;
    }
    return bins > 0 ? std::sqrt (sum / static_cast<double> (bins)) / static_cast<double> (use) : 0.0;
}

float maxSlewDbAfter (const juce::AudioBuffer<float>& buf, double sampleRate, int triggerSample, int windowSamples) noexcept
{
    const float* data = buf.getReadPointer (0);
    float body = 0.0f;
    const int bodyStart = juce::jmax (0, triggerSample - static_cast<int> (sampleRate * 0.15));
    for (int i = bodyStart; i < triggerSample; ++i)
        body = juce::jmax (body, std::abs (data[i]));
    float worst = 0.0f;
    const int end = juce::jmin (buf.getNumSamples(), triggerSample + windowSamples);
    for (int i = triggerSample + 1; i < end; ++i)
    {
        const float slew = std::abs (data[i] - data[i - 1]);
        worst = juce::jmax (worst, slew);
    }
    if (body < 1.0e-9f)
        return -120.0f;
    return 20.0f * std::log10 ((worst / body) + 1.0e-12f);
}

junovax::dsp::RuntimeParams baseDry() noexcept
{
    junovax::dsp::RuntimeParams p {};
    p.dcoSawOn = false;
    p.dcoPulseOn = false;
    p.dcoSubOn = false;
    p.filterCutoff = 1.0f;
    p.filterRes = 0.0f;
    p.chorusMode = 0;
    p.hpfMode = 0;
    p.masterGainDb = 0.0f;
    p.vcaGateMode = false;
    p.ampAttack = 0.001f;
    p.ampDecay = 0.05f;
    p.ampSustain = 1.0f;
    p.ampRelease = 0.4f;
    p.oversampleMode = 1;
    return p;
}
} // namespace

int main()
{
    constexpr int c2 = 36;
    const float fundC2 = midiNoteToHz (c2);
    junovax::dsp::SynthEngine engine;

    std::cout << "=== pass8 candidate scan (ship path baseline) ===\n";

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto noise = baseDry();
        noise.dcoNoise = 100.0f;
        noise.measurementBypassFilter = false;
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 0);
        juce::AudioBuffer<float> buf;
        render (engine, noise, midi, sr, static_cast<int> (sr * 2.0), buf);
        const double hf = bandRms (buf, sr, 6500.0f, 16000.0f);
        const double mid = bandRms (buf, sr, 400.0f, 2500.0f);
        const double hfDb = 20.0 * std::log10 (hf + 1e-12);
        const double ratioDb = 20.0 * std::log10 ((hf / (mid + 1e-12)) + 1e-12);
        std::cout << "noise_hf@" << static_cast<int> (sr) << " ratio_6k16k_vs_mid_db=" << ratioDb << " hf_rms_db=" << hfDb << "\n";

        auto subOnly = baseDry();
        subOnly.dcoSubOn = true;
        subOnly.dcoSubLvl = 100.0f;
        subOnly.dcoSubOct = 0;
        subOnly.measurementBypassFilter = true;
        subOnly.measurementLegacyOsc = false;
        juce::MidiBuffer subMidi;
        subMidi.addEvent (juce::MidiMessage::noteOn (1, c2, static_cast<juce::uint8> (110)), 0);
        juce::AudioBuffer<float> subBuf;
        render (engine, subOnly, subMidi, sr, static_cast<int> (sr * 2.0), subBuf);
        const int use = juce::jmin (subBuf.getNumSamples(), juce::jmin (16384, static_cast<int> (sr * 1.5)));
        const int offset = subBuf.getNumSamples() - use;
        float fundMag = 0.0f;
        float aliasMag = 0.0f;
        const int fundBin = juce::jmax (1, static_cast<int> (std::round (fundC2 * static_cast<float> (use) / static_cast<float> (sr))));
        for (int k = 12; k < use / 2; ++k)
        {
            const float freq = static_cast<float> (k) * static_cast<float> (sr) / static_cast<float> (use);
            float re = 0.0f;
            float im = 0.0f;
            const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (use);
            for (int i = 0; i < use; ++i)
            {
                const float s = subBuf.getSample (0, offset + i);
                re += s * std::cos (omega * static_cast<float> (i));
                im -= s * std::sin (omega * static_cast<float> (i));
            }
            const float mag = re * re + im * im;
            if (k == fundBin)
                fundMag = mag;
            const bool isHarm = std::fmod (freq + fundC2 * 0.02f, fundC2) < fundC2 * 0.04f;
            if (! isHarm && freq > fundC2 * 1.5f && freq < 0.45f * static_cast<float> (sr))
                aliasMag = juce::jmax (aliasMag, mag);
        }
        const float aliasDb = 10.0f * std::log10 ((aliasMag / (fundMag + 1.0e-20f)) + 1.0e-12f);
        std::cout << "sub_c2_alias@" << static_cast<int> (sr) << " worst_inharm_vs_fund_db=" << aliasDb << "\n";

        auto release = baseDry();
        release.dcoSawOn = true;
        release.filterCutoff = 0.35f;
        release.filterRes = 0.72f;
        release.ampSustain = 0.8f;
        release.ampRelease = 0.35f;
        release.oversampleMode = 2;
        juce::MidiBuffer relMidi;
        const int noteOnSample = 0;
        const int noteOffSample = static_cast<int> (sr * 0.6);
        relMidi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), noteOnSample);
        relMidi.addEvent (juce::MidiMessage::noteOff (1, 60), noteOffSample);
        juce::AudioBuffer<float> relBuf;
        render (engine, release, relMidi, sr, static_cast<int> (sr * 1.2), relBuf);
        const float slew = maxSlewDbAfter (relBuf, sr, noteOffSample, static_cast<int> (sr * 0.008));
        std::cout << "note_off_slew@" << static_cast<int> (sr) << " db=" << slew << "\n";
    }

    junovax::dsp::RuntimeParams retrigBase = baseDry();
    retrigBase.dcoSawOn = true;
    retrigBase.filterCutoff = 0.5f;
    retrigBase.filterRes = 0.55f;
    retrigBase.ampAttack = 0.0015f;
    retrigBase.ampDecay = 0.16f;
    retrigBase.ampSustain = 0.0f;
    retrigBase.ampRelease = 0.28f;
    retrigBase.oversampleMode = 2;
    constexpr double period = 0.08;

    auto renderRetrig = [&] (bool legacyAmp, bool legacySkip, juce::AudioBuffer<float>& out, double sampleRate) {
        junovax::dsp::SynthEngine eng;
        auto p = retrigBase;
        p.measurementLegacyAmpRetrigger = legacyAmp;
        p.measurementLegacyLegatoSkipStages = legacySkip;
        p.measurementLegacyRetriggerFilterReset = legacySkip;
        const int total = static_cast<int> (sampleRate * 1.6);
        eng.prepare (sampleRate, 512);
        eng.setParams (p);
        eng.reset();
        out.setSize (2, total, false, true, true);
        out.clear();
        juce::AudioBuffer<float> block (2, 512);
        int written = 0;
        const int periodSamples = static_cast<int> (period * sampleRate);
        while (written < total)
        {
            const int n = std::min (512, total - written);
            juce::MidiBuffer mb;
            for (int off = 0; off < n; off += periodSamples)
                mb.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), off);
            block.setSize (2, n, false, false, true);
            eng.render (block, mb);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, written, block, ch, 0, n);
            written += n;
        }
    };

    auto ampBumpDb = [&] (const juce::AudioBuffer<float>& buf, double sampleRate) {
        const int win = juce::jmax (8, static_cast<int> (0.0035 * sampleRate));
        float worst = -120.0f;
        for (int k = 1; k < 20; ++k)
        {
            const int i0 = static_cast<int> (k * period * sampleRate);
            if (i0 + win >= buf.getNumSamples())
                break;
            float body = 0.0f;
            for (int j = 4; j < juce::jmin (win, 64); ++j)
                body = juce::jmax (body, std::abs (buf.getSample (0, i0 + j)));
            float spike = 0.0f;
            for (int j = 0; j < win / 2; ++j)
                spike = juce::jmax (spike, std::abs (buf.getSample (0, i0 + j)));
            worst = juce::jmax (worst, 20.0f * std::log10 ((spike / (body + 1.0e-9f)) + 1.0e-12f));
        }
        return worst;
    };

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        juce::AudioBuffer<float> ship, dry;
        renderRetrig (false, false, ship, sr);
        auto dryP = retrigBase;
        dryP.measurementBypassFilter = true;
        junovax::dsp::SynthEngine eng;
        eng.prepare (sr, 512);
        eng.setParams (dryP);
        eng.reset();
        const int total = static_cast<int> (sr * 1.6);
        dry.setSize (2, total, false, true, true);
        dry.clear();
        juce::AudioBuffer<float> block (2, 512);
        int written = 0;
        const int periodSamples = static_cast<int> (period * sr);
        while (written < total)
        {
            const int n = std::min (512, total - written);
            juce::MidiBuffer mb;
            for (int off = 0; off < n; off += periodSamples)
                mb.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), off);
            block.setSize (2, n, false, false, true);
            eng.render (block, mb);
            for (int ch = 0; ch < 2; ++ch)
                dry.copyFrom (ch, written, block, ch, 0, n);
            written += n;
        }
        std::cout << "amp_bump@" << static_cast<int> (sr)
                  << " ship_filt=" << ampBumpDb (ship, sr)
                  << " dry_osc=" << ampBumpDb (dry, sr) << "\n";
    }

    auto benchCpu = [&] (double sampleRateHz, bool legacyNoise) {
        junovax::dsp::SynthEngine eng;
        eng.prepare (sampleRateHz, 512);
        junovax::dsp::RuntimeParams p = baseDry();
        p.dcoNoise = 100.0f;
        p.voiceMode = 0;
        p.measurementLegacyNoiseLp = legacyNoise;
        eng.setParams (p);
        eng.reset();
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        for (int n = 48; n < 72; ++n)
            midi.addEvent (juce::MidiMessage::noteOn (1, n, static_cast<juce::uint8> (95)), 0);
        constexpr int iterations = 400;
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < iterations; ++i)
        {
            buf.clear();
            juce::MidiBuffer mb;
            if (i == 0)
                mb = midi;
            eng.render (buf, mb);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
        const double blockMs = (512.0 / sampleRateHz) * 1000.0;
        return (ms / static_cast<double> (iterations)) / blockMs * 100.0;
    };

    std::cout << "cpu_noise_poly_chord:\n";
    for (double sr : { 48000.0, 96000.0 })
    {
        const double before = benchCpu (sr, true);
        const double after = benchCpu (sr, false);
        std::cout << " sr=" << static_cast<int> (sr) << " legacy_pct=" << before << " ship_pct=" << after
                  << " delta_pp=" << (after - before) << "\n";
    }

    return EXIT_SUCCESS;
}