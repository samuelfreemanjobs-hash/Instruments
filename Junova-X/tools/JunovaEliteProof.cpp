#include "DSP/OctaveMipSawBank.h"
#include "DSP/SynthEngine.h"
#include "DSP/ZdfMoogLadder.h"
#include "Presets/PresetParams.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    file.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());
    if (stream == nullptr)
        return false;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        format.createWriterFor (stream.get(), sampleRate, static_cast<unsigned int> (buffer.getNumChannels()), 16, {}, 0));
    if (writer == nullptr)
        return false;
    stream.release();
    return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

float midiNoteToHz (int note) noexcept
{
    return 440.0f * std::pow (2.0f, (static_cast<float> (note) - 69.0f) / 12.0f);
}

int samplesForIntegerCycles (double sampleRate, float hz, int minCycles = 96) noexcept
{
    const double period = static_cast<double> (sampleRate) / static_cast<double> (hz);
    const int cycles = juce::jmax (minCycles, static_cast<int> (std::ceil (2.0 * sampleRate / period)));
    return static_cast<int> (std::round (static_cast<double> (cycles) * period));
}

void renderEngine (junovax::dsp::SynthEngine& engine,
                   junovax::dsp::RuntimeParams params,
                   int midiNote,
                   double seconds,
                   double sampleRate,
                   juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();

    const float hz = midiNoteToHz (midiNote);
    int totalSamples = static_cast<int> (seconds * sampleRate);
    if (params.dcoSawOn && ! params.dcoPulseOn && ! params.dcoSubOn)
        totalSamples = samplesForIntegerCycles (sampleRate, hz, 128);

    out.setSize (2, totalSamples, false, true, true);
    out.clear();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, midiNote, static_cast<juce::uint8> (110)), 0);

    juce::AudioBuffer<float> block (2, 512);
    int written = 0;
    while (written < totalSamples)
    {
        const int n = std::min (512, totalSamples - written);
        block.setSize (2, n, false, false, true);
        block.clear();
        juce::MidiBuffer blockMidi;
        if (written == 0)
            blockMidi = midi;
        engine.render (block, blockMidi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

junovax::dsp::RuntimeParams dryC7SawBase() noexcept
{
    junovax::dsp::RuntimeParams p {};
    p.dcoSawOn = true;
    p.dcoPulseOn = false;
    p.dcoSubOn = false;
    p.dcoNoise = 0.0f;
    p.dcoLfoMod = 0.0f;
    p.pwmSourceLfo = false;
    p.drift = 0.0f;
    p.chorusMode = 0;
    p.hpfMode = 0;
    p.filterCutoff = 1.0f;
    p.filterRes = 0.0f;
    p.vcfEnv = 0.0f;
    p.vcfLfo = 0.0f;
    p.vcfDrive = 0.0f;
    p.dcoOctave = 2;
    p.width = 0.0f;
    p.masterGainDb = 0.0f;
    p.vcaGateMode = true;
    p.ampAttack = 0.00005f;
    p.ampDecay = 0.01f;
    p.ampSustain = 1.0f;
    p.filtSustain = 1.0f;
    return p;
}

void normalizePeakCeiling (juce::AudioBuffer<float>& buf, float ceilingDbfs = -0.5f) noexcept
{
    float peak = 0.0f;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        for (int i = 0; i < buf.getNumSamples(); ++i)
            peak = juce::jmax (peak, std::abs (buf.getSample (ch, i)));
    const float target = juce::Decibels::decibelsToGain (ceilingDbfs);
    if (peak < 1.0e-9f)
        return;
    const float gain = juce::jmin (1.0f, target / peak);
    if (gain >= 0.9999f && gain <= 1.0001f)
        return;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        buf.applyGain (ch, 0, buf.getNumSamples(), gain);
}

float maxSlewDb (const juce::AudioBuffer<float>& buf, double sampleRate, double onsetSec, double winMs = 6.0) noexcept
{
    const int i0 = static_cast<int> (onsetSec * sampleRate);
    const int win = juce::jmax (16, static_cast<int> (winMs * 0.001 * sampleRate));
    if (i0 + win >= buf.getNumSamples())
        return -120.0f;
    float bodyPeak = 0.0f;
    for (int i = win / 2; i < win; ++i)
        bodyPeak = juce::jmax (bodyPeak, std::abs (buf.getSample (0, i0 + i)));
    float maxDiff = 0.0f;
    float prev = buf.getSample (0, i0);
    for (int i = 1; i < win; ++i)
    {
        const float s = buf.getSample (0, i0 + i);
        maxDiff = juce::jmax (maxDiff, std::abs (s - prev));
        prev = s;
    }
    return 20.0f * std::log10 ((maxDiff / (bodyPeak + 1.0e-9f)) + 1.0e-12f);
}

float worstRetrigSlewDb (const juce::AudioBuffer<float>& buf, double sampleRate, double periodSec, int maxHits = 24, double winMs = 4.0) noexcept
{
    float worst = -120.0f;
    for (int k = 1; k < maxHits; ++k)
    {
        const double onset = static_cast<double> (k) * periodSec;
        const float s = maxSlewDb (buf, sampleRate, onset, winMs);
        worst = juce::jmax (worst, s);
    }
    return worst;
}

/** Peak increase vs local body right after each held-note retrigger (amp punch / choke metric). */
float worstRetrigAmpBumpDb (const juce::AudioBuffer<float>& buf, double sampleRate, double periodSec, int maxHits = 24, double winMs = 3.5) noexcept
{
    float worst = -120.0f;
    const int win = juce::jmax (8, static_cast<int> (winMs * 0.001 * sampleRate));
    for (int k = 1; k < maxHits; ++k)
    {
        const int i0 = static_cast<int> (static_cast<double> (k) * periodSec * sampleRate);
        if (i0 + win >= buf.getNumSamples())
            break;
        float bodyPeak = 0.0f;
        for (int j = 4; j < juce::jmin (win, 64); ++j)
            bodyPeak = juce::jmax (bodyPeak, std::abs (buf.getSample (0, i0 + j)));
        float spike = 0.0f;
        for (int j = 0; j < juce::jmin (win / 2, 48); ++j)
            spike = juce::jmax (spike, std::abs (buf.getSample (0, i0 + j)));
        const float bump = 20.0f * std::log10 ((spike / (bodyPeak + 1.0e-9f)) + 1.0e-12f);
        worst = juce::jmax (worst, bump);
    }
    return worst;
}

/** Peak HF bin during upward LFO crests (9 Hz mod); tracks filter opening, not static harmonics. */
float sweepCrestPeakHz (const juce::AudioBuffer<float>& buf,
                        double sampleRate,
                        double modHz,
                        float freqMin,
                        float freqMax) noexcept
{
    const int hop = 128;
    const int nfft = 2048;
    float bestHz = 0.0f;
    float bestMag = 0.0f;
    std::vector<float> window (static_cast<std::size_t> (nfft), 0.0f);
    for (int i = 0; i < nfft; ++i)
        window[static_cast<std::size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i)
                                                                            / static_cast<float> (nfft - 1));
    const double twoPiMod = juce::MathConstants<double>::twoPi * modHz;
    for (int start = static_cast<int> (sampleRate * 0.25); start + nfft < buf.getNumSamples(); start += hop)
    {
        const double tCenter = (static_cast<double> (start) + static_cast<double> (nfft) * 0.5) / sampleRate;
        const double mod = std::sin (twoPiMod * tCenter);
        if (mod < 0.92)
            continue;
        for (int k = 8; k < nfft / 2; ++k)
        {
            const float freq = static_cast<float> (k) * static_cast<float> (sampleRate) / static_cast<float> (nfft);
            if (freq < freqMin || freq > freqMax)
                continue;
            float re = 0.0f;
            float im = 0.0f;
            const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (nfft);
            for (int i = 0; i < nfft; ++i)
            {
                const float s = buf.getSample (0, start + i) * window[static_cast<std::size_t> (i)];
                re += s * std::cos (omega * static_cast<float> (i));
                im -= s * std::sin (omega * static_cast<float> (i));
            }
            const float mag = re * re + im * im;
            if (mag > bestMag)
            {
                bestMag = mag;
                bestHz = freq;
            }
        }
    }
    return bestHz;
}

float sweepCrestCentroidHz (const juce::AudioBuffer<float>& buf, double sampleRate, double modHz) noexcept
{
    const int hop = 128;
    const int nfft = 2048;
    const double twoPiMod = juce::MathConstants<double>::twoPi * modHz;
    std::vector<float> window (static_cast<std::size_t> (nfft), 0.0f);
    for (int i = 0; i < nfft; ++i)
        window[static_cast<std::size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i)
                                                                            / static_cast<float> (nfft - 1));
    double weighted = 0.0;
    double magSum = 0.0;
    for (int start = static_cast<int> (sampleRate * 0.25); start + nfft < buf.getNumSamples(); start += hop)
    {
        const double tCenter = (static_cast<double> (start) + static_cast<double> (nfft) * 0.5) / sampleRate;
        if (std::sin (twoPiMod * tCenter) < 0.9)
            continue;
        for (int k = 12; k < nfft / 2; ++k)
        {
            const double freq = static_cast<double> (k) * sampleRate / static_cast<double> (nfft);
            if (freq < 4200.0 || freq > 11500.0)
                continue;
            float re = 0.0f;
            float im = 0.0f;
            const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (nfft);
            for (int i = 0; i < nfft; ++i)
            {
                const float s = buf.getSample (0, start + i) * window[static_cast<std::size_t> (i)];
                re += s * std::cos (omega * static_cast<float> (i));
                im -= s * std::sin (omega * static_cast<float> (i));
            }
            const double mag = static_cast<double> (re * re + im * im);
            weighted += freq * mag;
            magSum += mag;
        }
    }
    return magSum > 1.0e-20 ? static_cast<float> (weighted / magSum) : 0.0f;
}

/** Fast 9 Hz mod: ship path should reach higher HF centroid than 28 ms-only smoothing. */
float sweepHighBandPeakHz (const juce::AudioBuffer<float>& buf, double sampleRate) noexcept
{
    return sweepCrestCentroidHz (buf, sampleRate, 9.0);
}

float hfZipperMetric (const juce::AudioBuffer<float>& buf, double sampleRate) noexcept
{
    const int n = buf.getNumSamples();
    if (n < 2048)
        return -120.0f;
    const int hop = 256;
    const int nfft = 2048;
    std::vector<float> window (static_cast<std::size_t> (nfft), 0.0f);
    for (int i = 0; i < nfft; ++i)
        window[static_cast<std::size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i)
                                                                            / static_cast<float> (nfft - 1));
    std::vector<float> prevHf;
    double fluxSum = 0.0;
    int frames = 0;
    for (int start = 0; start + nfft < n; start += hop)
    {
        std::vector<float> hfMag;
        hfMag.reserve (static_cast<std::size_t> (nfft / 2));
        const int bins = nfft / 2;
        for (int k = 10; k < bins; ++k)
        {
            const float freq = static_cast<float> (k) * static_cast<float> (sampleRate) / static_cast<float> (nfft);
            if (freq < 5500.0f)
                continue;
            if (freq > 16000.0f)
                break;
            float re = 0.0f;
            float im = 0.0f;
            const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (nfft);
            for (int i = 0; i < nfft; ++i)
            {
                const float s = buf.getSample (0, start + i) * window[static_cast<std::size_t> (i)];
                re += s * std::cos (omega * static_cast<float> (i));
                im -= s * std::sin (omega * static_cast<float> (i));
            }
            hfMag.push_back (std::sqrt (re * re + im * im));
        }
        if (! prevHf.empty())
        {
            double flux = 0.0;
            const int count = static_cast<int> (std::min (prevHf.size(), hfMag.size()));
            for (int i = 0; i < count; ++i)
                flux += std::abs (static_cast<double> (hfMag[static_cast<std::size_t> (i)] - prevHf[static_cast<std::size_t> (i)]));
            fluxSum += flux;
            ++frames;
        }
        prevHf = std::move (hfMag);
    }
    float body = 0.0f;
    for (int i = n / 4; i < n; ++i)
        body = juce::jmax (body, std::abs (buf.getSample (0, i)));
    if (frames < 1 || body < 1.0e-9f)
        return -120.0f;
    const float avgFlux = static_cast<float> (fluxSum / static_cast<double> (frames));
    return 20.0f * std::log10 ((avgFlux / body) + 1.0e-12f);
}

void renderVcfModZipper (junovax::dsp::SynthEngine& engine,
                         junovax::dsp::RuntimeParams params,
                         double sampleRate,
                         juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();
    const int total = static_cast<int> (sampleRate * 2.5);
    out.setSize (2, total, false, true, true);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer noteOn;
    noteOn.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (105)), 0);
    int written = 0;
    while (written < total)
    {
        const int chunk = 128;
        const int n = std::min (chunk, total - written);
        const double tSec = static_cast<double> (written) / sampleRate;
        params.filterCutoff = 0.14f + 0.62f * (0.5f + 0.5f * std::sin (tSec * 9.0 * juce::MathConstants<double>::twoPi));
        engine.setParams (params);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer mb;
        if (written == 0)
            mb = noteOn;
        engine.render (block, mb);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

void renderHpfStep (junovax::dsp::SynthEngine& engine,
                    junovax::dsp::RuntimeParams params,
                    double sampleRate,
                    double stepSec,
                    juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();
    const int total = static_cast<int> (sampleRate * 2.0);
    out.setSize (2, total, false, true, true);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer noteOn;
    noteOn.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), 0);
    int written = 0;
    while (written < total)
    {
        const int chunk = 64;
        const int n = std::min (chunk, total - written);
        const double tSec = static_cast<double> (written) / sampleRate;
        params.hpfMode = (tSec >= stepSec) ? 3 : 0;
        engine.setParams (params);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer mb;
        if (written == 0)
            mb = noteOn;
        engine.render (block, mb);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

void renderHpfBypassOff (junovax::dsp::SynthEngine& engine,
                         junovax::dsp::RuntimeParams params,
                         double sampleRate,
                         double stepSec,
                         juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();
    const int total = static_cast<int> (sampleRate * 2.0);
    out.setSize (2, total, false, true, true);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer noteOn;
    noteOn.addEvent (juce::MidiMessage::noteOn (1, 48, static_cast<juce::uint8> (110)), 0);
    params.hpfMode = 3;
    int written = 0;
    while (written < total)
    {
        const int chunk = 64;
        const int n = std::min (chunk, total - written);
        const double tSec = static_cast<double> (written) / sampleRate;
        params.hpfMode = (tSec >= stepSec) ? 0 : 3;
        engine.setParams (params);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer mb;
        if (written == 0)
            mb = noteOn;
        engine.render (block, mb);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

void renderPolyReleaseRetrig (junovax::dsp::SynthEngine& engine,
                              junovax::dsp::RuntimeParams params,
                              double sampleRate,
                              juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();
    const int total = static_cast<int> (sampleRate * 1.5);
    out.setSize (2, total, false, true, true);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    const int offSamples = static_cast<int> (0.11 * sampleRate);
    const int retrigSamples = static_cast<int> (0.22 * sampleRate);
    int written = 0;
    while (written < total)
    {
        const int n = std::min (64, total - written);
        block.setSize (2, n, false, false, true);
        juce::MidiBuffer mb;
        if (written == 0)
            mb.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), 0);
        if (written <= offSamples && written + n > offSamples)
            mb.addEvent (juce::MidiMessage::noteOff (1, 60, 0.0f), offSamples - written);
        if (written <= retrigSamples && written + n > retrigSamples)
            mb.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), retrigSamples - written);
        engine.render (block, mb);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

float attackHfVsFundDb (const juce::AudioBuffer<float>& buf, double sampleRate, int note, double onsetSec, double winMs = 35.0) noexcept
{
    const int i0 = static_cast<int> (onsetSec * sampleRate);
    const int win = juce::jmax (256, static_cast<int> (winMs * 0.001 * sampleRate));
    if (i0 + win >= buf.getNumSamples())
        return -120.0f;
    const float fundHz = midiNoteToHz (note);
    float fundMag = 0.0f;
    float hfMag = 0.0f;
    const float omega0 = juce::MathConstants<float>::twoPi * fundHz / static_cast<float> (sampleRate);
    for (int i = 0; i < win; ++i)
    {
        const float s = buf.getSample (0, i0 + i);
        const float t = static_cast<float> (i);
        fundMag += s * std::cos (omega0 * t);
        hfMag += s * std::cos (omega0 * 4.0f * t);
    }
    return 20.0f * std::log10 ((std::abs (hfMag) / (std::abs (fundMag) + 1.0e-9f)) + 1.0e-12f);
}

void renderRetrig16th (junovax::dsp::SynthEngine& engine,
                       junovax::dsp::RuntimeParams params,
                       double sampleRate,
                       juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();
    const int total = static_cast<int> (sampleRate * 2.0);
    out.setSize (2, total, false, true, true);
    out.clear();
    juce::AudioBuffer<float> block (2, 512);
    int written = 0;
    const int period = static_cast<int> (sampleRate * 0.08);
    while (written < total)
    {
        juce::MidiBuffer retrigMidi;
        const int n = std::min (512, total - written);
        for (int off = 0; off < n; off += period)
            retrigMidi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (110)), off);
        block.setSize (2, n, false, false, true);
        engine.render (block, retrigMidi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

void renderPolySteal (junovax::dsp::SynthEngine& engine,
                      junovax::dsp::RuntimeParams params,
                      double sampleRate,
                      juce::AudioBuffer<float>& out)
{
    engine.prepare (sampleRate, 512);
    engine.setParams (params);
    engine.reset();

    const double totalSec = 4.5;
    const int totalSamples = static_cast<int> (totalSec * sampleRate);
    out.setSize (2, totalSamples, false, true, true);
    out.clear();

    juce::AudioBuffer<float> block (2, 512);
    int written = 0;
    const int notes[] = { 48, 51, 55, 58, 62, 65, 67 };
    const double spacingSec = 0.55;
    while (written < totalSamples)
    {
        const double tSec = static_cast<double> (written) / sampleRate;
        juce::MidiBuffer midi;
        for (int n = 0; n < 7; ++n)
        {
            const double noteOnT = static_cast<double> (n) * spacingSec;
            if (tSec <= noteOnT && noteOnT < tSec + 512.0 / sampleRate)
            {
                const int sampleOffset = static_cast<int> ((noteOnT - tSec) * sampleRate);
                midi.addEvent (juce::MidiMessage::noteOn (1, notes[n], static_cast<juce::uint8> (105)), sampleOffset);
            }
        }
        const int n = std::min (512, totalSamples - written);
        block.setSize (2, n, false, false, true);
        engine.render (block, midi);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, written, block, ch, 0, n);
        written += n;
    }
}

float peakDbfs (const juce::AudioBuffer<float>& buf) noexcept
{
    float peak = 0.0f;
    for (int i = 0; i < buf.getNumSamples(); ++i)
        peak = juce::jmax (peak, std::abs (buf.getSample (0, i)));
    return 20.0f * std::log10 (peak + 1.0e-9f);
}

float estimatePitchHz (const juce::AudioBuffer<float>& buf, double sampleRate) noexcept
{
    const int n = buf.getNumSamples();
    const int tail = std::min (n, static_cast<int> (sampleRate * 0.5));
    const int offset = n - tail;
    int bestLag = 0;
    float bestCorr = -1.0f;
    const int minLag = static_cast<int> (sampleRate / 4000.0);
    const int maxLag = static_cast<int> (sampleRate / 40.0);
    for (int lag = minLag; lag < maxLag; ++lag)
    {
        double corr = 0.0;
        for (int i = 0; i < tail - lag; ++i)
            corr += static_cast<double> (buf.getSample (0, offset + i)) * buf.getSample (0, offset + i + lag);
        if (corr > bestCorr)
        {
            bestCorr = static_cast<float> (corr);
            bestLag = lag;
        }
    }
    return bestLag > 0 ? static_cast<float> (sampleRate) / static_cast<float> (bestLag) : 0.0f;
}

float normToCutoffHz (float norm, double sampleRate) noexcept
{
    const float minHz = 40.0f;
    const float maxHz = static_cast<float> (sampleRate * 0.45);
    return minHz * std::pow (maxHz / minHz, juce::jlimit (0.0f, 1.0f, norm));
}

int runPythonPlot (const char* scriptName, const juce::File& outDir, const juce::String& extraArgs = {})
{
    juce::File scriptPath = juce::File::getCurrentWorkingDirectory().getChildFile ("Junova-X/tools").getChildFile (scriptName);
    if (! scriptPath.existsAsFile())
        scriptPath = juce::File ("/agent/repos/Instruments/Junova-X/tools").getChildFile (scriptName);

    juce::String cmd = "python3 \"" + scriptPath.getFullPathName() + "\" \"" + outDir.getFullPathName() + "\"";
    if (extraArgs.isNotEmpty())
        cmd << " " << extraArgs;
    return std::system (cmd.toRawUTF8());
}

int runPlotScript (const juce::File& outDir, float expectedHz)
{
    return runPythonPlot ("plot_elite_spectrum.py", outDir, juce::String (expectedHz, 2));
}
} // namespace

int main (int argc, char** argv)
{
    const juce::File outDir = argc > 1 ? juce::File (argv[1]) : juce::File ("/opt/cursor/artifacts/junova-elite-audio");
    outDir.createDirectory();

    {
        junovax::dsp::ZdfMoogLadder bench;
        bench.prepare (44100.0);
        const float fc = normToCutoffHz (0.62f, 44100.0);
        bench.setTargets (fc, 1.0f, 1.05f);
        float p = 0.0f;
        juce::Random rnd (0xA11CEu);
        for (int i = 0; i < 44100 * 3; ++i)
        {
            const float exc = 3.0e-7f * (rnd.nextFloat() * 2.0f - 1.0f);
            const float y = bench.process (0.0f, exc);
            if (i > 44100)
                p = juce::jmax (p, std::abs (y));
        }
        std::cout << "zdf_ladder_isolated_peak=" << p << " (~" << (20.0f * std::log10 (p + 1e-9f)) << " dBFS) fc~" << fc << "\n";
    }

    constexpr double sr = 44100.0;
    constexpr int c7 = 96;
    const float fundHz = midiNoteToHz (c7);

    {
        const int n = samplesForIntegerCycles (sr, fundHz, 256);
        juce::AudioBuffer<float> bankBuf (1, n);
        junovax::dsp::OctaveMipSawBank bank;
        bank.prepare (sr);
        double phase = 0.0;
        const double phaseInc = static_cast<double> (fundHz) / sr;
        for (int i = 0; i < n; ++i)
        {
            phase += phaseInc;
            bankBuf.setSample (0, i, bank.saw (phase, phaseInc) * 0.11f);
        }
        juce::AudioBuffer<float> stereo (2, n);
        stereo.copyFrom (0, 0, bankBuf, 0, 0, n);
        stereo.copyFrom (1, 0, bankBuf, 0, 0, n);
        writeWav (outDir.getChildFile ("c7-mip-bank-direct.wav"), stereo, sr);
    }

    junovax::dsp::SynthEngine engine;

    auto naive = dryC7SawBase();
    naive.measurementLegacyOsc = true;
    naive.measurementBypassFilter = true;
    naive.oversampleMode = 0;

    auto eliteOsc = dryC7SawBase();
    eliteOsc.measurementLegacyOsc = false;
    eliteOsc.measurementBypassFilter = true;
    eliteOsc.oversampleMode = 0;

    juce::AudioBuffer<float> bufNaive;
    juce::AudioBuffer<float> bufElite;
    renderEngine (engine, naive, c7, 2.0, sr, bufNaive);
    renderEngine (engine, eliteOsc, c7, 2.0, sr, bufElite);

    writeWav (outDir.getChildFile ("c7-saw-before.wav"), bufNaive, sr);
    writeWav (outDir.getChildFile ("c7-saw-elite.wav"), bufElite, sr);

    auto elite = dryC7SawBase();
    elite.oversampleMode = 2;
    junovax::dsp::RuntimeParams sweep = elite;
    sweep.filterRes = 0.72f;
    sweep.filterCutoff = 0.05f;
    sweep.ampAttack = 0.002f;
    juce::AudioBuffer<float> bufSweep;
    renderEngine (engine, sweep, 60, 2.5, sr, bufSweep);
    writeWav (outDir.getChildFile ("filter-sweep.wav"), bufSweep, sr);

    junovax::dsp::RuntimeParams selfOsc = dryC7SawBase();
    selfOsc.dcoSawOn = false;
    selfOsc.dcoPulseOn = false;
    selfOsc.dcoSubOn = false;
    selfOsc.filterRes = 1.0f;
    selfOsc.filterCutoff = 0.62f;
    selfOsc.vcfEnv = 0.0f;
    selfOsc.vcfKey = 0.0f;
    selfOsc.vcfLfo = 0.0f;
    selfOsc.ampAttack = 0.001f;
    selfOsc.ampSustain = 1.0f;
    selfOsc.filtAttack = 0.001f;
    selfOsc.filtSustain = 1.0f;
    selfOsc.oversampleMode = 2;
    juce::AudioBuffer<float> bufSelf;
    renderEngine (engine, selfOsc, 72, 3.0, sr, bufSelf);
    writeWav (outDir.getChildFile ("filter-self-osc.wav"), bufSelf, sr);

    const float selfPeakDb = peakDbfs (bufSelf);
    const float selfPitch = estimatePitchHz (bufSelf, sr);
    const float selfPitchFft = [&bufSelf, sr]() -> float
    {
        const int n = juce::jmin (bufSelf.getNumSamples(), static_cast<int> (sr));
        const int offset = bufSelf.getNumSamples() - n;
        float maxMag = 0.0f;
        int maxBin = 0;
        std::vector<float> window (static_cast<std::size_t> (n), 0.0f);
        for (int i = 0; i < n; ++i)
            window[static_cast<std::size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i)
                                                                               / static_cast<float> (n - 1));
        for (int k = 20; k < n / 4; ++k)
        {
            float re = 0.0f;
            float im = 0.0f;
            const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (n);
            for (int i = 0; i < n; ++i)
            {
                const float s = bufSelf.getSample (0, offset + i) * window[static_cast<std::size_t> (i)];
                re += s * std::cos (omega * static_cast<float> (i));
                im -= s * std::sin (omega * static_cast<float> (i));
            }
            const float mag = re * re + im * im;
            if (mag > maxMag)
            {
                maxMag = mag;
                maxBin = k;
            }
        }
        return static_cast<float> (maxBin) * static_cast<float> (sr) / static_cast<float> (n);
    }();
    const float selfCutoffHz = normToCutoffHz (selfOsc.filterCutoff, sr);

    for (int mode = 1; mode <= 3; ++mode)
    {
        junovax::dsp::RuntimeParams ch = elite;
        ch.chorusMode = mode;
        ch.dcoPulseOn = true;
        juce::AudioBuffer<float> bufCh;
        renderEngine (engine, ch, 57, 3.0, sr, bufCh);
        writeWav (outDir.getChildFile ("chorus-mode-" + juce::String (mode) + ".wav"), bufCh, sr);
    }

    const auto& presets = junovax::presets::getFactoryPresets();
    const int demoIds[] = { 0, 1, 8, 12, 16, 20, 24, 32 };
    for (int id : demoIds)
    {
        if (id >= static_cast<int> (presets.size()))
            continue;
        const auto& preset = presets[static_cast<std::size_t> (id)];
        junovax::dsp::RuntimeParams p = dryC7SawBase();
        const auto& pp = preset.params;
        p.masterGainDb = pp.masterGain;
        p.filterCutoff = pp.filterCutoff;
        p.filterRes = pp.filterRes;
        p.chorusMode = pp.chorusMode;
        p.dcoSawOn = pp.dcoSawOn;
        p.dcoPulseOn = pp.dcoPulseOn;
        p.drift = pp.drift;
        p.dcoOctave = pp.dcoOctave;
        p.oversampleMode = 1;
        juce::AudioBuffer<float> bufP;
        renderEngine (engine, p, 60, 2.5, sr, bufP);
        const juce::String safeName (preset.name.data(), static_cast<int> (preset.name.size()));
        writeWav (outDir.getChildFile ("preset-" + juce::String (id) + "-" + safeName + ".wav"), bufP, sr);
    }

    junovax::dsp::RuntimeParams cpuParams = elite;
    cpuParams.voiceMode = 0;
    junovax::dsp::SynthEngine cpuEngine;
    cpuEngine.prepare (sr, 512);
    cpuEngine.setParams (cpuParams);
    cpuEngine.reset();
    juce::AudioBuffer<float> cpuBuf (2, 512);
    juce::MidiBuffer midi;
    for (int n = 48; n < 72; ++n)
        midi.addEvent (juce::MidiMessage::noteOn (1, n, static_cast<juce::uint8> (95)), 0);

    const auto t0 = std::chrono::steady_clock::now();
    constexpr int iterations = 400;
    for (int i = 0; i < iterations; ++i)
    {
        cpuBuf.clear();
        juce::MidiBuffer mb;
        if (i == 0)
            mb = midi;
        cpuEngine.render (cpuBuf, mb);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
    const double blockMs = (512.0 / sr) * 1000.0;
    const double cpuPct = (ms / static_cast<double> (iterations)) / blockMs * 100.0;

    std::ofstream bench (outDir.getChildFile ("cpu-benchmark.txt").getFullPathName().toStdString());
    bench << "c7_expected_hz=" << fundHz << "\n";
    bench << "self_osc_peak_dbfs=" << selfPeakDb << "\n";
    bench << "self_osc_pitch_hz=" << selfPitch << "\n";
    bench << "self_osc_fft_peak_hz=" << selfPitchFft << "\n";
    bench << "self_osc_cutoff_hz=" << selfCutoffHz << "\n";
    bench << "iterations=" << iterations << "\nblock=512 @ " << sr << " Hz\n";
    bench << "total_ms=" << ms << "\nper_block_ms=" << (ms / static_cast<double> (iterations)) << "\n";
    bench << "cpu_percent_one_core=" << cpuPct << "\n";

    runPlotScript (outDir, fundHz);

    {
        junovax::dsp::RuntimeParams stealBase = dryC7SawBase();
        stealBase.measurementBypassFilter = false;
        stealBase.measurementLegacyVoiceSteal = false;
        stealBase.voiceMode = 0;
        stealBase.dcoOctave = 1;
        stealBase.filterCutoff = 0.42f;
        stealBase.filterRes = 0.38f;
        stealBase.ampAttack = 0.003f;
        stealBase.ampDecay = 0.35f;
        stealBase.ampSustain = 1.0f;
        stealBase.ampRelease = 2.0f;
        stealBase.oversampleMode = 2;

        auto pr159Steal = stealBase;
        pr159Steal.measurementPr159VoiceStealRegression = true;
        juce::AudioBuffer<float> bufStealPr159;
        juce::AudioBuffer<float> bufStealFixed;
        renderPolySteal (engine, pr159Steal, sr, bufStealPr159);
        renderPolySteal (engine, stealBase, sr, bufStealFixed);
        writeWav (outDir.getChildFile ("voice-steal-pr159-regression.wav"), bufStealPr159, sr);
        writeWav (outDir.getChildFile ("voice-steal-fixed.wav"), bufStealFixed, sr);
        writeWav (outDir.getChildFile ("voice-steal-before.wav"), bufStealPr159, sr);
        writeWav (outDir.getChildFile ("voice-steal-after.wav"), bufStealFixed, sr);

        auto legacySteal = stealBase;
        legacySteal.measurementLegacyVoiceSteal = true;
        juce::AudioBuffer<float> bufStealLegacy;
        renderPolySteal (engine, legacySteal, sr, bufStealLegacy);
        writeWav (outDir.getChildFile ("voice-steal-legacy-v0.wav"), bufStealLegacy, sr);

        const double stealOnset = 6.0 * 0.55;
        const float slewPr159 = maxSlewDb (bufStealPr159, sr, stealOnset, 6.0);
        const float slewFixed = maxSlewDb (bufStealFixed, sr, stealOnset, 6.0);
        const float slewLegacy = maxSlewDb (bufStealLegacy, sr, stealOnset, 6.0);
        std::ofstream stealBench (outDir.getChildFile ("voice-steal-metrics.txt").getFullPathName().toStdString());
        stealBench << "steal_onset_sec=" << stealOnset << "\n";
        stealBench << "max_slew_vs_body_db_pr159_regression=" << slewPr159 << "\n";
        stealBench << "max_slew_vs_body_db_fixed=" << slewFixed << "\n";
        stealBench << "max_slew_vs_body_db_legacy_v0=" << slewLegacy << "\n";
        stealBench << "slew_improvement_pr159_to_fixed_db=" << (slewPr159 - slewFixed) << "\n";
        std::cout << "voice_steal_slew_pr159_db=" << slewPr159 << " fixed_db=" << slewFixed
                  << " legacy_v0_db=" << slewLegacy << "\n";

        auto pwmOnly = dryC7SawBase();
        pwmOnly.dcoSawOn = false;
        pwmOnly.dcoPulseOn = true;
        pwmOnly.measurementLegacyOsc = true;
        pwmOnly.measurementBypassFilter = true;
        pwmOnly.dcoPwm = 25.0f;
        pwmOnly.pwmSourceLfo = false;
        auto pwmElite = pwmOnly;
        pwmElite.measurementLegacyOsc = false;
        juce::AudioBuffer<float> bufPwmNaive;
        juce::AudioBuffer<float> bufPwmElite;
        renderEngine (engine, pwmOnly, c7, 2.0, sr, bufPwmNaive);
        renderEngine (engine, pwmElite, c7, 2.0, sr, bufPwmElite);
        writeWav (outDir.getChildFile ("pwm-c7-before.wav"), bufPwmNaive, sr);
        writeWav (outDir.getChildFile ("pwm-c7-after.wav"), bufPwmElite, sr);

        auto sweepFixed = dryC7SawBase();
        sweepFixed.oversampleMode = 0;
        sweepFixed.measurementDisableAdaptiveFilterOs = true;
        sweepFixed.filterRes = 0.90f;
        sweepFixed.filterCutoff = 0.05f;
        sweepFixed.ampAttack = 0.002f;
        auto sweepAdaptive = sweepFixed;
        sweepAdaptive.measurementDisableAdaptiveFilterOs = false;
        juce::AudioBuffer<float> bufOs1;
        juce::AudioBuffer<float> bufOs2;
        renderEngine (engine, sweepFixed, 48, 2.5, sr, bufOs1);
        renderEngine (engine, sweepAdaptive, 48, 2.5, sr, bufOs2);
        writeWav (outDir.getChildFile ("filter-sweep-before.wav"), bufOs1, sr);
        writeWav (outDir.getChildFile ("filter-sweep-after.wav"), bufOs2, sr);

        auto retrigBase = dryC7SawBase();
        retrigBase.measurementLegacyVoiceSteal = false;
        retrigBase.filterCutoff = 0.5f;
        retrigBase.filterRes = 0.55f;
        retrigBase.ampAttack = 0.0015f;
        retrigBase.ampDecay = 0.12f;
        retrigBase.ampSustain = 0.55f;
        retrigBase.ampRelease = 0.18f;
        retrigBase.oversampleMode = 2;

        retrigBase.ampSustain = 0.0f;
        retrigBase.ampDecay = 0.16f;
        retrigBase.ampRelease = 0.28f;
        auto retrigLegacy = retrigBase;
        retrigLegacy.measurementLegacyRetriggerFilterReset = true;
        retrigLegacy.measurementLegacyLegatoSkipStages = true;
        auto retrigElite = retrigBase;
        juce::AudioBuffer<float> bufRetrigBefore;
        juce::AudioBuffer<float> bufRetrigAfter;
        renderRetrig16th (engine, retrigLegacy, sr, bufRetrigBefore);
        renderRetrig16th (engine, retrigElite, sr, bufRetrigAfter);

        constexpr double retrigPeriodSec = 0.08;
        const float slewBefore = worstRetrigSlewDb (bufRetrigBefore, sr, retrigPeriodSec);
        const float slewAfter = worstRetrigSlewDb (bufRetrigAfter, sr, retrigPeriodSec);
        const float bumpBefore = worstRetrigAmpBumpDb (bufRetrigBefore, sr, retrigPeriodSec);
        const float bumpAfter = worstRetrigAmpBumpDb (bufRetrigAfter, sr, retrigPeriodSec);

        normalizePeakCeiling (bufRetrigBefore);
        normalizePeakCeiling (bufRetrigAfter);

        writeWav (outDir.getChildFile ("retrigger-16th-before.wav"), bufRetrigBefore, sr);
        writeWav (outDir.getChildFile ("retrigger-16th-after.wav"), bufRetrigAfter, sr);
        writeWav (outDir.getChildFile ("retrigger-16th.wav"), bufRetrigAfter, sr);

        auto chokePunch = retrigElite;
        chokePunch.measurementLegacyLegatoAmpPunch = true;
        chokePunch.measurementLegacyFiltLegatoRetrig = true;
        juce::AudioBuffer<float> bufChokeBefore;
        juce::AudioBuffer<float> bufChokeAfter;
        {
            junovax::dsp::SynthEngine chokeEngine;
            renderRetrig16th (chokeEngine, chokePunch, sr, bufChokeBefore);
            renderRetrig16th (chokeEngine, retrigElite, sr, bufChokeAfter);
        }
        const float chokeBumpBefore = worstRetrigAmpBumpDb (bufChokeBefore, sr, retrigPeriodSec);
        const float chokeBumpAfter = worstRetrigAmpBumpDb (bufChokeAfter, sr, retrigPeriodSec);
        normalizePeakCeiling (bufChokeBefore);
        normalizePeakCeiling (bufChokeAfter);
        writeWav (outDir.getChildFile ("retrigger-choke-before.wav"), bufChokeBefore, sr);
        writeWav (outDir.getChildFile ("retrigger-choke-after.wav"), bufChokeAfter, sr);

        std::ofstream retrigBench (outDir.getChildFile ("retrigger-metrics.txt").getFullPathName().toStdString());
        retrigBench << "retrigger_period_sec=" << retrigPeriodSec << "\n";
        retrigBench << "worst_slew_vs_body_db_before=" << slewBefore << "\n";
        retrigBench << "worst_slew_vs_body_db_after=" << slewAfter << "\n";
        retrigBench << "slew_improvement_db=" << (slewBefore - slewAfter) << "\n";
        retrigBench << "worst_amp_bump_db_before=" << bumpBefore << "\n";
        retrigBench << "worst_amp_bump_db_after=" << bumpAfter << "\n";
        retrigBench << "amp_bump_improvement_db=" << (bumpBefore - bumpAfter) << "\n";
        retrigBench << "choke_amp_bump_db_before=" << chokeBumpBefore << "\n";
        retrigBench << "choke_amp_bump_db_after=" << chokeBumpAfter << "\n";
        retrigBench << "choke_amp_bump_improvement_db=" << (chokeBumpBefore - chokeBumpAfter) << "\n";
        retrigBench << "peak_ceiling_dbfs=-0.5\n";
        std::cout << "retrigger_worst_slew_before_db=" << slewBefore << " after_db=" << slewAfter
                  << " improvement_db=" << (slewBefore - slewAfter)
                  << " amp_bump_before_db=" << bumpBefore << " amp_bump_after_db=" << bumpAfter
                  << " amp_bump_improvement_db=" << (bumpBefore - bumpAfter)
                  << " choke_bump_before_db=" << chokeBumpBefore << " choke_bump_after_db=" << chokeBumpAfter
                  << " choke_improvement_db=" << (chokeBumpBefore - chokeBumpAfter) << "\n";

        auto hpfBase = dryC7SawBase();
        hpfBase.dcoNoise = 22.0f;
        hpfBase.dcoSawOn = true;
        hpfBase.dcoPulseOn = false;
        hpfBase.dcoSubOn = false;
        hpfBase.filterCutoff = 0.72f;
        hpfBase.filterRes = 0.18f;
        hpfBase.chorusMode = 0;
        hpfBase.hpfMode = 0;
        hpfBase.oversampleMode = 1;
        constexpr double hpfStepSec = 0.5;
        auto hpfSnap = hpfBase;
        hpfSnap.measurementLegacyHpfCoeffSnap = true;
        auto hpfSmooth = hpfBase;
        juce::AudioBuffer<float> bufHpfBefore;
        juce::AudioBuffer<float> bufHpfAfter;
        {
            junovax::dsp::SynthEngine hpfEngine;
            renderHpfStep (hpfEngine, hpfSnap, sr, hpfStepSec, bufHpfBefore);
            renderHpfStep (hpfEngine, hpfSmooth, sr, hpfStepSec, bufHpfAfter);
        }
        const float hpfSlewBefore = maxSlewDb (bufHpfBefore, sr, hpfStepSec, 1.8);
        const float hpfSlewAfter = maxSlewDb (bufHpfAfter, sr, hpfStepSec, 1.8);
        normalizePeakCeiling (bufHpfBefore);
        normalizePeakCeiling (bufHpfAfter);
        writeWav (outDir.getChildFile ("hpf-step-before.wav"), bufHpfBefore, sr);
        writeWav (outDir.getChildFile ("hpf-step-after.wav"), bufHpfAfter, sr);
        std::ofstream hpfBench (outDir.getChildFile ("hpf-step-metrics.txt").getFullPathName().toStdString());
        hpfBench << "hpf_step_sec=" << hpfStepSec << "\n";
        hpfBench << "hpf_mode_after=3\n";
        hpfBench << "max_slew_vs_body_db_before=" << hpfSlewBefore << "\n";
        hpfBench << "max_slew_vs_body_db_after=" << hpfSlewAfter << "\n";
        hpfBench << "slew_improvement_db=" << (hpfSlewBefore - hpfSlewAfter) << "\n";
        hpfBench << "peak_ceiling_dbfs=-0.5\n";
        std::cout << "hpf_step_before_db=" << hpfSlewBefore << " after_db=" << hpfSlewAfter
                  << " improvement_db=" << (hpfSlewBefore - hpfSlewAfter) << "\n";

        constexpr double hpfOffStepSec = 0.5;
        auto hpfBypassBase = dryC7SawBase();
        hpfBypassBase.dcoNoise = 18.0f;
        hpfBypassBase.dcoSawOn = true;
        hpfBypassBase.filterCutoff = 0.7f;
        hpfBypassBase.hpfMode = 3;
        hpfBypassBase.oversampleMode = 1;
        auto hpfBypassLegacy = hpfBypassBase;
        hpfBypassLegacy.measurementLegacyHpfBypassSnap = true;
        auto hpfBypassShip = hpfBypassBase;
        juce::AudioBuffer<float> bufHpfOffBefore;
        juce::AudioBuffer<float> bufHpfOffAfter;
        {
            junovax::dsp::SynthEngine eng;
            renderHpfBypassOff (eng, hpfBypassLegacy, sr, hpfOffStepSec, bufHpfOffBefore);
            renderHpfBypassOff (eng, hpfBypassShip, sr, hpfOffStepSec, bufHpfOffAfter);
        }
        const float hpfOffSlewBefore = maxSlewDb (bufHpfOffBefore, sr, hpfOffStepSec, 2.2);
        const float hpfOffSlewAfter = maxSlewDb (bufHpfOffAfter, sr, hpfOffStepSec, 2.2);
        normalizePeakCeiling (bufHpfOffBefore);
        normalizePeakCeiling (bufHpfOffAfter);
        writeWav (outDir.getChildFile ("hpf-bypass-off-before.wav"), bufHpfOffBefore, sr);
        writeWav (outDir.getChildFile ("hpf-bypass-off-after.wav"), bufHpfOffAfter, sr);
        std::ofstream hpfOffBench (outDir.getChildFile ("hpf-bypass-off-metrics.txt").getFullPathName().toStdString());
        hpfOffBench << "hpf_off_step_sec=" << hpfOffStepSec << "\n";
        hpfOffBench << "max_slew_vs_body_db_before=" << hpfOffSlewBefore << "\n";
        hpfOffBench << "max_slew_vs_body_db_after=" << hpfOffSlewAfter << "\n";
        hpfOffBench << "slew_improvement_db=" << (hpfOffSlewBefore - hpfOffSlewAfter) << "\n";
        hpfOffBench << "peak_ceiling_dbfs=-0.5\n";
        std::cout << "hpf_bypass_off_before_db=" << hpfOffSlewBefore << " after_db=" << hpfOffSlewAfter
                  << " improvement_db=" << (hpfOffSlewBefore - hpfOffSlewAfter) << "\n";

        junovax::dsp::RuntimeParams releaseBase = dryC7SawBase();
        releaseBase.dcoSawOn = true;
        releaseBase.filterCutoff = 0.35f;
        releaseBase.filterRes = 0.62f;
        releaseBase.vcfEnv = 72.0f;
        releaseBase.filtAttack = 0.004f;
        releaseBase.filtDecay = 0.18f;
        releaseBase.filtSustain = 0.2f;
        releaseBase.filtRelease = 0.45f;
        releaseBase.ampAttack = 0.002f;
        releaseBase.ampDecay = 0.14f;
        releaseBase.ampSustain = 0.0f;
        releaseBase.ampRelease = 0.42f;
        releaseBase.voiceMode = 0;
        releaseBase.oversampleMode = 1;
        auto releaseBug = releaseBase;
        releaseBug.measurementLegacyPolyReleaseFiltBug = true;
        auto releaseShip = releaseBase;
        juce::AudioBuffer<float> bufReleaseBefore;
        juce::AudioBuffer<float> bufReleaseAfter;
        const double srRelease48 = 48000.0;
        {
            junovax::dsp::SynthEngine eng;
            renderPolyReleaseRetrig (eng, releaseBug, sr, bufReleaseBefore);
            renderPolyReleaseRetrig (eng, releaseShip, sr, bufReleaseAfter);
        }
        juce::AudioBuffer<float> bufRelease48;
        {
            junovax::dsp::SynthEngine eng;
            renderPolyReleaseRetrig (eng, releaseShip, srRelease48, bufRelease48);
        }
        const float retrigHfBefore = attackHfVsFundDb (bufReleaseBefore, sr, 60, 0.22);
        const float retrigHfAfter = attackHfVsFundDb (bufReleaseAfter, sr, 60, 0.22);
        const float retrigHf48 = attackHfVsFundDb (bufRelease48, srRelease48, 60, 0.22);
        normalizePeakCeiling (bufReleaseBefore);
        normalizePeakCeiling (bufReleaseAfter);
        normalizePeakCeiling (bufRelease48);
        writeWav (outDir.getChildFile ("release-retrig-filt-before.wav"), bufReleaseBefore, sr);
        writeWav (outDir.getChildFile ("release-retrig-filt-after.wav"), bufReleaseAfter, sr);
        writeWav (outDir.getChildFile ("release-retrig-filt-48k.wav"), bufRelease48, srRelease48);
        writeWav (outDir.getChildFile ("demo-release-retrig-pluck.wav"), bufReleaseAfter, sr);
        std::ofstream relBench (outDir.getChildFile ("release-retrig-filt-metrics.txt").getFullPathName().toStdString());
        relBench << "midi_note=60\n";
        relBench << "second_attack_hf_vs_fund_db_before=" << retrigHfBefore << "\n";
        relBench << "second_attack_hf_vs_fund_db_after=" << retrigHfAfter << "\n";
        relBench << "hf_improvement_db=" << (retrigHfAfter - retrigHfBefore) << "\n";
        relBench << "second_attack_hf_vs_fund_db_48k=" << retrigHf48 << "\n";
        relBench << "peak_ceiling_dbfs=-0.5\n";
        std::cout << "release_retrig_hf_before_db=" << retrigHfBefore << " after_db=" << retrigHfAfter
                  << " improvement_db=" << (retrigHfAfter - retrigHfBefore) << " hf_48k_db=" << retrigHf48 << "\n";

        junovax::dsp::RuntimeParams zipperBase = elite;
        zipperBase.filterRes = 0.62f;
        zipperBase.vcfEnv = 55.0f;
        zipperBase.vcfKey = 70.0f;
        zipperBase.filtSustain = 0.85f;
        zipperBase.filtDecay = 0.35f;
        zipperBase.chorusMode = 0;
        zipperBase.dcoNoise = 0.0f;
        zipperBase.oversampleMode = 2;
        zipperBase.measurementDisableAdaptiveFilterOs = true;

        auto zipperSnap = zipperBase;
        zipperSnap.measurementLegacyVcfParamSnap = true;
        zipperSnap.measurementLegacyVcfCoeffSnap = true;
        auto zipperElite = zipperBase;
        auto zipperSlow = zipperBase;
        zipperSlow.measurementLegacySlowVcfSmooth = true;

        juce::AudioBuffer<float> bufZipBefore;
        juce::AudioBuffer<float> bufZipAfter;
        juce::AudioBuffer<float> bufZipSlow;
        renderVcfModZipper (engine, zipperSnap, sr, bufZipBefore);
        renderVcfModZipper (engine, zipperElite, sr, bufZipAfter);
        renderVcfModZipper (engine, zipperSlow, sr, bufZipSlow);

        const float zipBefore = hfZipperMetric (bufZipBefore, sr);
        const float zipAfter = hfZipperMetric (bufZipAfter, sr);
        const float peakBefore = sweepHighBandPeakHz (bufZipBefore, sr);
        const float peakAfter = sweepHighBandPeakHz (bufZipAfter, sr);
        const float peakSlow28 = sweepHighBandPeakHz (bufZipSlow, sr);

        normalizePeakCeiling (bufZipBefore);
        normalizePeakCeiling (bufZipAfter);
        normalizePeakCeiling (bufZipSlow);
        writeWav (outDir.getChildFile ("vcf-zipper-before.wav"), bufZipBefore, sr);
        writeWav (outDir.getChildFile ("vcf-zipper-after.wav"), bufZipAfter, sr);
        writeWav (outDir.getChildFile ("vcf-zipper-slow-28ms.wav"), bufZipSlow, sr);

        std::ofstream zipBench (outDir.getChildFile ("vcf-zipper-metrics.txt").getFullPathName().toStdString());
        zipBench << "mod_rate_hz=9\n";
        zipBench << "hf_stft_flux_db_before=" << zipBefore << "\n";
        zipBench << "hf_stft_flux_db_after=" << zipAfter << "\n";
        zipBench << "zipper_improvement_db=" << (zipBefore - zipAfter) << "\n";
        zipBench << "sweep_peak_hz_before=" << peakBefore << "\n";
        zipBench << "sweep_peak_hz_after=" << peakAfter << "\n";
        zipBench << "sweep_peak_hz_slow_28ms=" << peakSlow28 << "\n";
        zipBench << "sweep_crest_band_hz=6500-10500\n";
        zipBench << "vcf_smooth_sec=0.008\n";
        zipBench << "peak_ceiling_dbfs=-0.5\n";
        std::cout << "vcf_zipper_before_db=" << zipBefore << " after_db=" << zipAfter
                  << " improvement_db=" << (zipBefore - zipAfter)
                  << " sweep_peak_before_hz=" << peakBefore << " after_hz=" << peakAfter
                  << " slow_28ms_hz=" << peakSlow28 << "\n";

        auto chorusFixture = dryC7SawBase();
        chorusFixture.dcoPulseOn = true;
        chorusFixture.dcoPwm = 60.0f;
        chorusFixture.filterCutoff = 0.72f;
        chorusFixture.filterRes = 0.12f;
        chorusFixture.ampSustain = 0.85f;
        chorusFixture.ampAttack = 0.003f;
        chorusFixture.ampDecay = 0.25f;
        chorusFixture.oversampleMode = 1;
        chorusFixture.chorusHiss = true;
        constexpr int chorusNote = 57;

        auto bandEnergyVsFund = [&] (const juce::AudioBuffer<float>& buf, double sampleRateHz, int midiNote, float loHz, float hiHz) -> float
        {
            const int n = buf.getNumSamples();
            const int tail = juce::jmin (n, static_cast<int> (sampleRateHz * 1.75));
            const int offset = juce::jmax (0, n - tail);
            const float chorusFundHz = midiNoteToHz (midiNote);
            const int nfft = 16384;
            std::vector<float> window (static_cast<std::size_t> (juce::jmin (tail, nfft)), 0.0f);
            for (int i = 0; i < static_cast<int> (window.size()); ++i)
                window[static_cast<std::size_t> (i)] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i)
                                                                                   / static_cast<float> (window.size() - 1));
            float fundMag = 0.0f;
            float bandMag = 0.0f;
            const int fundBin = juce::jmax (1, static_cast<int> (std::round (chorusFundHz * static_cast<float> (window.size()) / static_cast<float> (sampleRateHz))));
            for (int k = 8; k < static_cast<int> (window.size()) / 2; ++k)
            {
                const float freq = static_cast<float> (k) * static_cast<float> (sampleRateHz) / static_cast<float> (window.size());
                float re = 0.0f;
                float im = 0.0f;
                const float omega = juce::MathConstants<float>::twoPi * static_cast<float> (k) / static_cast<float> (window.size());
                for (int i = 0; i < static_cast<int> (window.size()); ++i)
                {
                    const float s = buf.getSample (0, offset + i) * window[static_cast<std::size_t> (i)];
                    re += s * std::cos (omega * static_cast<float> (i));
                    im -= s * std::sin (omega * static_cast<float> (i));
                }
                const float mag = re * re + im * im;
                if (k == fundBin)
                    fundMag = mag;
                if (freq >= loHz && freq < hiHz)
                    bandMag += mag;
            }
            return 10.0f * std::log10 ((bandMag / (fundMag + 1.0e-20f)) + 1.0e-12f);
        };

        auto renderChorusAb = [&] (int mode, double sampleRateHz, bool legacy, juce::AudioBuffer<float>& buf)
        {
            auto p = chorusFixture;
            p.chorusMode = mode;
            p.measurementLegacyChorus = legacy;
            renderEngine (engine, p, chorusNote, 3.0, sampleRateHz, buf);
        };

        juce::AudioBuffer<float> bufChorusBefore;
        juce::AudioBuffer<float> bufChorusAfter;
        renderChorusAb (2, sr, true, bufChorusBefore);
        renderChorusAb (2, sr, false, bufChorusAfter);

        juce::AudioBuffer<float> bufDualBefore;
        juce::AudioBuffer<float> bufDualAfter;
        renderChorusAb (3, sr, true, bufDualBefore);
        renderChorusAb (3, sr, false, bufDualAfter);

        constexpr double sr48 = 48000.0;
        juce::AudioBuffer<float> buf48Before;
        juce::AudioBuffer<float> buf48After;
        renderChorusAb (2, sr48, true, buf48Before);
        renderChorusAb (2, sr48, false, buf48After);

        constexpr double sr96 = 96000.0;
        juce::AudioBuffer<float> buf96Before;
        juce::AudioBuffer<float> buf96After;
        renderChorusAb (2, sr96, true, buf96Before);
        renderChorusAb (2, sr96, false, buf96After);

        auto stereoWidthDb = [&] (const juce::AudioBuffer<float>& buf) -> float
        {
            const int i0 = static_cast<int> (sr * 0.9);
            const int i1 = static_cast<int> (sr * 2.5);
            double midE = 0.0;
            double sideE = 0.0;
            for (int i = i0; i < i1 && i < buf.getNumSamples(); ++i)
            {
                const float l = buf.getSample (0, i);
                const float r = buf.getNumChannels() > 1 ? buf.getSample (1, i) : l;
                const float m = 0.5f * (l + r);
                const float s = 0.5f * (l - r);
                midE += static_cast<double> (m * m);
                sideE += static_cast<double> (s * s);
            }
            return 20.0f * std::log10 (static_cast<float> (std::sqrt (sideE) / (std::sqrt (midE) + 1.0e-9)) + 1.0e-12f);
        };

        const float modIiLoBefore = bandEnergyVsFund (bufChorusBefore, sr, chorusNote, 5500.0f, 10000.0f);
        const float modIiLoAfter = bandEnergyVsFund (bufChorusAfter, sr, chorusNote, 5500.0f, 10000.0f);
        const float modDualLoBefore = bandEnergyVsFund (bufDualBefore, sr, chorusNote, 5500.0f, 10000.0f);
        const float modDualLoAfter = bandEnergyVsFund (bufDualAfter, sr, chorusNote, 5500.0f, 10000.0f);
        const float mod48Before = bandEnergyVsFund (buf48Before, sr48, chorusNote, 5500.0f, 10000.0f);
        const float mod48After = bandEnergyVsFund (buf48After, sr48, chorusNote, 5500.0f, 10000.0f);
        const float mod96Before = bandEnergyVsFund (buf96Before, sr96, chorusNote, 5500.0f, 12000.0f);
        const float mod96After = bandEnergyVsFund (buf96After, sr96, chorusNote, 5500.0f, 12000.0f);
        const float widthBefore = stereoWidthDb (bufDualBefore);
        const float widthAfter = stereoWidthDb (bufDualAfter);

        normalizePeakCeiling (bufChorusBefore);
        normalizePeakCeiling (bufChorusAfter);
        normalizePeakCeiling (bufDualBefore);
        normalizePeakCeiling (bufDualAfter);
        normalizePeakCeiling (buf48Before);
        normalizePeakCeiling (buf48After);
        normalizePeakCeiling (buf96Before);
        normalizePeakCeiling (buf96After);
        writeWav (outDir.getChildFile ("chorus-ii-before.wav"), bufChorusBefore, sr);
        writeWav (outDir.getChildFile ("chorus-ii-after.wav"), bufChorusAfter, sr);
        writeWav (outDir.getChildFile ("chorus-i-ii-before.wav"), bufDualBefore, sr);
        writeWav (outDir.getChildFile ("chorus-i-ii-after.wav"), bufDualAfter, sr);
        writeWav (outDir.getChildFile ("chorus-ii-48k-before.wav"), buf48Before, sr48);
        writeWav (outDir.getChildFile ("chorus-ii-48k-after.wav"), buf48After, sr48);
        writeWav (outDir.getChildFile ("chorus-ii-96k-before.wav"), buf96Before, sr96);
        writeWav (outDir.getChildFile ("chorus-ii-96k-after.wav"), buf96After, sr96);

        std::ofstream chorusBench (outDir.getChildFile ("chorus-mod-metrics.txt").getFullPathName().toStdString());
        chorusBench << "baseline=pr218_measurementLegacyChorus\n";
        chorusBench << "baseline_detail=Hermite, wet_lpf=0.14, clock_lpf=0.06, shared_dual_tap\n";
        chorusBench << "midi_note=" << chorusNote << "\n";
        chorusBench << "chorus_ii_44k1_5_5_10k_db_before=" << modIiLoBefore << "\n";
        chorusBench << "chorus_ii_44k1_5_5_10k_db_after=" << modIiLoAfter << "\n";
        chorusBench << "chorus_i_ii_44k1_5_5_10k_db_before=" << modDualLoBefore << "\n";
        chorusBench << "chorus_i_ii_44k1_5_5_10k_db_after=" << modDualLoAfter << "\n";
        chorusBench << "chorus_i_ii_improvement_5_5_10k_db=" << (modDualLoBefore - modDualLoAfter) << "\n";
        chorusBench << "chorus_ii_48k_5_5_10k_db_before=" << mod48Before << "\n";
        chorusBench << "chorus_ii_48k_5_5_10k_db_after=" << mod48After << "\n";
        chorusBench << "chorus_ii_48k_improvement_db=" << (mod48Before - mod48After) << "\n";
        chorusBench << "chorus_ii_96k_5_5_12k_db_before=" << mod96Before << "\n";
        chorusBench << "chorus_ii_96k_5_5_12k_db_after=" << mod96After << "\n";
        chorusBench << "chorus_ii_96k_improvement_db=" << (mod96Before - mod96After) << "\n";
        chorusBench << "stereo_width_db_before=" << widthBefore << "\n";
        chorusBench << "stereo_width_db_after=" << widthAfter << "\n";
        chorusBench << "peak_ceiling_dbfs=-0.5\n";
        std::cout << "chorus_i_ii_5_10k_before_db=" << modDualLoBefore << " after_db=" << modDualLoAfter
                  << " improvement_db=" << (modDualLoBefore - modDualLoAfter)
                  << " chorus_ii_96k_improvement_db=" << (mod96Before - mod96After) << "\n";

        auto benchChorusCpu = [&] (bool legacy) -> double
        {
            engine.prepare (sr, 512);
            junovax::dsp::RuntimeParams cp = chorusFixture;
            cp.chorusMode = 3;
            cp.measurementLegacyChorus = legacy;
            engine.setParams (cp);
            engine.reset();
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 57, static_cast<juce::uint8> (100)), 0);
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100)), 0);
            midi.addEvent (juce::MidiMessage::noteOn (1, 64, static_cast<juce::uint8> (100)), 0);
            const auto t0 = std::chrono::steady_clock::now();
            constexpr int iters = 400;
            for (int i = 0; i < iters; ++i)
            {
                buf.clear();
                juce::MidiBuffer mb;
                if (i == 0)
                    mb = midi;
                engine.render (buf, mb);
            }
            const auto t1 = std::chrono::steady_clock::now();
            const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
            const double blockMs = (512.0 / sr) * 1000.0;
            return (ms / static_cast<double> (iters)) / blockMs * 100.0;
        };
        const double cpuChorusLegacy = benchChorusCpu (true);
        const double cpuChorusShip = benchChorusCpu (false);
        chorusBench << "cpu_percent_chorus_iii_legacy=" << cpuChorusLegacy << "\n";
        chorusBench << "cpu_percent_chorus_iii_ship=" << cpuChorusShip << "\n";
        chorusBench << "cpu_delta_pp=" << (cpuChorusShip - cpuChorusLegacy) << "\n";
        std::cout << "chorus_iii_cpu_legacy_pct=" << cpuChorusLegacy << " ship_pct=" << cpuChorusShip << "\n";
    }

    runPlotScript (outDir, fundHz);
    runPythonPlot ("plot_retrigger.py", outDir, "0.08");
    runPythonPlot ("plot_vcf_zipper.py", outDir);
    runPythonPlot ("plot_hpf_step.py", outDir, "0.5");
    runPythonPlot ("plot_hpf_bypass_off.py", outDir, "0.5");
    runPythonPlot ("plot_release_retrig.py", outDir, "0.22");
    runPythonPlot ("plot_chorus_mod.py", outDir);

    std::cout << "JunovaEliteProof wrote " << outDir.getFullPathName() << "\n";
    std::cout << "self_osc_peak_dbfs=" << selfPeakDb << " pitch_hz=" << selfPitch << " fft_peak_hz=" << selfPitchFft
              << " cutoff_hz=" << selfCutoffHz << '\n';
    return EXIT_SUCCESS;
}