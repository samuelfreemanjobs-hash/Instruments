// Offline elite-pass metrics for V Voyager (48 kHz / 512 default).
#include "SynthProcessor.h"
#include "SynthParameterIds.h"
#include <JuceHeader.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 512;

void setParam01(juce::AudioProcessorValueTreeState& apvts, std::string_view id, float value01)
{
    if (auto* p = apvts.getParameter(std::string(id)))
        p->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value01));
}

void setParamReal(juce::AudioProcessorValueTreeState& apvts, std::string_view id, float realValue)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(std::string(id))))
        setParam01(apvts, id, p->convertTo0to1(realValue));
}

void setChoiceIndex(juce::AudioProcessorValueTreeState& apvts, std::string_view id, int choiceIndex)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(std::string(id))))
    {
        const int n = juce::jmax(1, p->choices.size());
        const float norm = n <= 1 ? 0.0f : static_cast<float>(choiceIndex) / static_cast<float>(n - 1);
        setParam01(apvts, id, norm);
    }
}

void initDrySaw(MoogVoyagerAudioProcessor& proc)
{
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::osc1Level, 1.0f);
    setParamReal(apvts, SynthParamIDs::osc2Level, 0.0f);
    setParamReal(apvts, SynthParamIDs::osc3Level, 0.0f);
    setParamReal(apvts, SynthParamIDs::noiseLevel, 0.0f);
    setParamReal(apvts, SynthParamIDs::subOscLevel, 0.0f);
    setChoiceIndex(apvts, SynthParamIDs::osc1Wave, 0); // saw
    setChoiceIndex(apvts, SynthParamIDs::osc1Octave, 2); // 0 oct
    setParamReal(apvts, SynthParamIDs::filterCutoff, 18000.0f);
    setParamReal(apvts, SynthParamIDs::filterResonance, 0.05f);
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    setParamReal(apvts, SynthParamIDs::lfoToFilter, 0.0f);
    setParamReal(apvts, SynthParamIDs::lfoToPitch, 0.0f);
    setParamReal(apvts, SynthParamIDs::ampAttack, 0.001f);
    setParamReal(apvts, SynthParamIDs::ampDecay, 0.25f);
    setParamReal(apvts, SynthParamIDs::ampSustain, 1.0f);
    setParamReal(apvts, SynthParamIDs::ampRelease, 2.0f);
    setParamReal(apvts, SynthParamIDs::filterAttack, 0.001f);
    setParamReal(apvts, SynthParamIDs::filterDecay, 0.25f);
    setParamReal(apvts, SynthParamIDs::filterSustain, 1.0f);
    setParamReal(apvts, SynthParamIDs::filterRelease, 2.0f);
    setParamReal(apvts, SynthParamIDs::mixerDrive, 1.0f);
    setChoiceIndex(apvts, SynthParamIDs::oversample, 0);
    setParamReal(apvts, SynthParamIDs::outputGainDb, -1.0f);
    setChoiceIndex(apvts, SynthParamIDs::moogStack, 0);
    setParamReal(apvts, SynthParamIDs::glideTime, 0.0f);
}

void initSubOnly(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::osc1Level, 0.0f);
    setParamReal(apvts, SynthParamIDs::subOscLevel, 1.0f);
}

void initPulseOnly(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    setChoiceIndex(proc.getApvts(), SynthParamIDs::osc1Wave, 3); // pulse
}

void initTriangleOnly(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    setChoiceIndex(proc.getApvts(), SynthParamIDs::osc1Wave, 2); // triangle
}

void resetVoiceState(MoogVoyagerAudioProcessor& proc)
{
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    proc.hardResetVoicesForOfflineHarness();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer allOff;
    allOff.addEvent(juce::MidiMessage::allNotesOff(1), 0);
    allOff.addEvent(juce::MidiMessage::allSoundOff(1), 0);
    for (int rep = 0; rep < 56; ++rep)
    {
        block.clear();
        juce::MidiBuffer midi;
        if (rep == 0)
            midi = allOff;
        proc.processBlock(block, midi);
    }
    proc.hardResetVoicesForOfflineHarness();
    proc.releaseResources();
}

double detectDominantFundamentalHz(const juce::AudioBuffer<float>& buf, int fftOrder = 14)
{
    const int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> window(static_cast<size_t>(fftSize * 2), 0.0f);
    const int start = buf.getNumSamples() / 4;
    const int end = juce::jmin(start + fftSize, buf.getNumSamples());
    const int copyN = end - start;
    for (int i = 0; i < copyN; ++i)
    {
        const float w = 0.5f * (1.0f - std::cos(juce::MathConstants<float>::twoPi * static_cast<float>(i)
                                                  / static_cast<float>(juce::jmax(1, copyN - 1))));
        window[static_cast<size_t>(i)] = buf.getSample(0, start + i) * w;
    }
    fft.performFrequencyOnlyForwardTransform(window.data());
    const double binHz = kSampleRate / static_cast<double>(fftSize);
    const int nyquistBin = fftSize / 2;
    int peakBin = 1;
    float peakMag = 0.0f;
    for (int bin = 1; bin < nyquistBin; ++bin)
    {
        const float mag = window[static_cast<size_t>(bin)];
        if (mag > peakMag)
        {
            peakMag = mag;
            peakBin = bin;
        }
    }
    return static_cast<double>(peakBin) * binHz;
}

void assertDominantMidiMatches(int expectedMidi, const juce::AudioBuffer<float>& buf, const char* label)
{
    const double hz = detectDominantFundamentalHz(buf);
    const float detectedMidi =
        69.0f + 12.0f * static_cast<float>(std::log2(juce::jmax(1.0, hz) / 440.0));
    const float errSemis = std::abs(detectedMidi - static_cast<float>(expectedMidi));
    if (errSemis > 0.55f)
    {
        std::cerr << "VoyagerEliteMetrics: fundamental mismatch on " << label
                  << " expected MIDI " << expectedMidi << " detected " << detectedMidi
                  << " (" << hz << " Hz)\n";
        std::exit(2);
    }
}

void assertDominantHzNear(double expectedHz, const juce::AudioBuffer<float>& buf, const char* label)
{
    const double hz = detectDominantFundamentalHz(buf);
    const double tolHz = juce::jmax(55.0, expectedHz * 0.09);
    if (std::abs(hz - expectedHz) > tolHz)
    {
        std::cerr << "VoyagerEliteMetrics: fundamental Hz mismatch on " << label << " expected "
                  << expectedHz << " detected " << hz << " Hz\n";
        std::exit(2);
    }
}

juce::AudioBuffer<float> renderHoldNote(MoogVoyagerAudioProcessor& proc, int midiNote, double durationSec,
                                        int noteOnOffsetSamples = 0)
{
    resetVoiceState(proc);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    const int totalSamples = static_cast<int>(durationSec * kSampleRate);
    juce::AudioBuffer<float> acc(1, totalSamples);
    acc.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, static_cast<juce::uint8>(110)), noteOnOffsetSamples);

    int pos = 0;
    while (pos < totalSamples)
    {
        const int n = juce::jmin(kBlockSize, totalSamples - pos);
        block.clear();
        juce::MidiBuffer slice;
        for (const auto metadata : midi)
        {
            const int t = metadata.samplePosition;
            if (t >= pos && t < pos + n)
                slice.addEvent(metadata.getMessage(), t - pos);
        }
        proc.processBlock(block, slice);
        for (int i = 0; i < n; ++i)
            acc.setSample(0, pos + i, (block.getSample(0, i) + block.getSample(1, i)) * 0.5f);
        pos += n;
    }

    {
        block.clear();
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::noteOff(1, midiNote), 0);
        proc.processBlock(block, off);
    }
    proc.hardResetVoicesForOfflineHarness();
    for (int tail = 0; tail < 8; ++tail)
    {
        block.clear();
        juce::MidiBuffer empty;
        proc.processBlock(block, empty);
    }
    resetVoiceState(proc);
    return acc;
}

float peakDbfs(const juce::AudioBuffer<float>& buf)
{
    float peak = 0.0f;
    for (int i = 0; i < buf.getNumSamples(); ++i)
        peak = juce::jmax(peak, std::abs(buf.getSample(0, i)));
    return peak > 1.0e-9f ? juce::Decibels::gainToDecibels(peak) : -120.0f;
}

/** Strongest FFT bin not explained by fundamental harmonics (±80 Hz windows). */
float aliasPeakDbfs(const juce::AudioBuffer<float>& buf, double fundamentalHz, double analysisSampleRate,
                    int fftOrder = 14)
{
    const int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> window(static_cast<size_t>(fftSize * 2), 0.0f);
    const int start = buf.getNumSamples() / 4;
    const int end = juce::jmin(start + fftSize, buf.getNumSamples());
    const int copyN = end - start;
    for (int i = 0; i < copyN; ++i)
    {
        const float w = 0.5f * (1.0f - std::cos(juce::MathConstants<float>::twoPi * static_cast<float>(i)
                                                  / static_cast<float>(juce::jmax(1, copyN - 1))));
        window[static_cast<size_t>(i)] = buf.getSample(0, start + i) * w;
    }

    fft.performFrequencyOnlyForwardTransform(window.data());

    const double binHz = analysisSampleRate / static_cast<double>(fftSize);
    const int nyquistBin = fftSize / 2;
    float maxAlias = 0.0f;
    float fundPeak = 0.0f;

    auto isNearHarmonic = [&](double freqHz) {
        if (fundamentalHz < 1.0)
            return false;
        const double ratio = freqHz / fundamentalHz;
        const double nearest = std::round(ratio);
        if (nearest < 1.0 || nearest > 96.0)
            return false;
        const double errHz = std::abs(freqHz - nearest * fundamentalHz);
        const double tolHz = juce::jmax(90.0, fundamentalHz * 0.11);
        return errHz < tolHz;
    };

    for (int bin = 1; bin < nyquistBin; ++bin)
    {
        const float mag = window[static_cast<size_t>(bin)];
        const double freq = bin * binHz;
        if (isNearHarmonic(freq))
            fundPeak = juce::jmax(fundPeak, mag);
        else if (freq > fundamentalHz * 1.5)
            maxAlias = juce::jmax(maxAlias, mag);
    }

    const float aliasDb = maxAlias > 1.0e-9f ? juce::Decibels::gainToDecibels(maxAlias) : -120.0f;
    juce::ignoreUnused(fundPeak);
    return aliasDb;
}

float fundamentalHzFromMidi(int note)
{
    return 440.0f * std::pow(2.0f, static_cast<float>(note - 69) / 12.0f);
}

juce::AudioBuffer<float> renderRetriggerClickDemo(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    setParamReal(proc.getApvts(), SynthParamIDs::glideTime, 0.0f);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    const int blockRepeats = 12;
    const int total = blockRepeats * kBlockSize;
    juce::AudioBuffer<float> acc(1, total);
    acc.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    constexpr int midiNote = 42;
    constexpr int kOnset = 8;
    for (int rep = 0; rep < blockRepeats; ++rep)
    {
        block.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOff(1, midiNote), 0);
        midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, static_cast<juce::uint8>(115)), kOnset);
        proc.processBlock(block, midi);
        const int offset = rep * kBlockSize;
        for (int i = 0; i < kBlockSize; ++i)
            acc.setSample(0, offset + i, (block.getSample(0, i) + block.getSample(1, i)) * 0.5f);
    }
    return acc;
}

float measureClickPeakDb(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    setParamReal(proc.getApvts(), SynthParamIDs::glideTime, 0.0f);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    juce::AudioBuffer<float> block(2, kBlockSize);
    float worst = 0.0f;
    const int midiNote = 42;
    constexpr int kOnset = 8;
    constexpr int kWindow = 96;
    for (int rep = 0; rep < 48; ++rep)
    {
        block.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOff(1, midiNote), 0);
        midi.addEvent(juce::MidiMessage::noteOn(1, midiNote, static_cast<juce::uint8>(115)), kOnset);
        proc.processBlock(block, midi);
        const int end = juce::jmin(block.getNumSamples(), kOnset + kWindow);
        for (int i = kOnset; i < end; ++i)
        {
            const float s = (block.getSample(0, i) + block.getSample(1, i)) * 0.5f;
            worst = juce::jmax(worst, std::abs(s));
        }
        juce::MidiBuffer tail;
        proc.processBlock(block, tail);
    }
    return worst > 1.0e-9f ? juce::Decibels::gainToDecibels(worst) : -120.0f;
}

juce::AudioBuffer<float> renderCutoffZipperStress(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::filterCutoff, 420.0f);
    setParamReal(apvts, SynthParamIDs::filterResonance, 0.72f);
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    const int total = static_cast<int>(0.55 * kSampleRate);
    juce::AudioBuffer<float> acc(1, total);
    acc.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(120)), 0);
    int pos = 0;
    for (int step = 0; step < 64 && pos < total; ++step)
    {
        setParamReal(apvts, SynthParamIDs::filterCutoff, 260.0f + static_cast<float>(step) * 220.0f);
        block.clear();
        proc.processBlock(block, midi);
        const int n = juce::jmin(block.getNumSamples(), total - pos);
        for (int i = 0; i < n; ++i)
            acc.setSample(0, pos + i, (block.getSample(0, i) + block.getSample(1, i)) * 0.5f);
        pos += n;
    }
    return acc;
}

float measureFilterRunawayDb(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::filterResonance, 1.0f);
    setParamReal(apvts, SynthParamIDs::filterCutoff, 12000.0f);
    setParamReal(apvts, SynthParamIDs::filterDrive, 2.5f);
    const auto buf = renderHoldNote(proc, 69, 2.5);
    return peakDbfs(buf);
}

float measureZipperDb(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    auto& apvts = proc.getApvts();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 50, static_cast<juce::uint8>(100)), 0);
    float worst = 0.0f;
    float prev = 0.0f;
    for (int step = 0; step < 80; ++step)
    {
        const float cutoff = 200.0f + static_cast<float>(step) * 180.0f;
        setParamReal(apvts, SynthParamIDs::filterCutoff, cutoff);
        block.clear();
        proc.processBlock(block, midi);
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const float s = (block.getSample(0, i) + block.getSample(1, i)) * 0.5f;
            const float delta = std::abs(s - prev);
            worst = juce::jmax(worst, delta);
            prev = s;
        }
    }
    return worst > 1.0e-9f ? juce::Decibels::gainToDecibels(worst) : -120.0f;
}

juce::AudioBuffer<float> renderResonanceZipperStress(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::filterCutoff, 520.0f);
    setParamReal(apvts, SynthParamIDs::filterResonance, 0.22f);
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    setParamReal(apvts, SynthParamIDs::filterDrive, 1.85f);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    const int total = static_cast<int>(0.55 * kSampleRate);
    juce::AudioBuffer<float> acc(1, total);
    acc.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 38, static_cast<juce::uint8>(118)), 0);
    int pos = 0;
    for (int step = 0; step < 64 && pos < total; ++step)
    {
        setParam01(apvts, SynthParamIDs::filterResonance, 0.08f + static_cast<float>(step) * (0.92f / 63.0f));
        block.clear();
        proc.processBlock(block, midi);
        const int n = juce::jmin(block.getNumSamples(), total - pos);
        for (int i = 0; i < n; ++i)
            acc.setSample(0, pos + i, (block.getSample(0, i) + block.getSample(1, i)) * 0.5f);
        pos += n;
    }
    return acc;
}

juce::AudioBuffer<float> renderFilterScrapeStress(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    auto& apvts = proc.getApvts();
    setParam01(apvts, SynthParamIDs::filterResonance, 0.82f);
    setParamReal(apvts, SynthParamIDs::filterCutoff, 220.0f);
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    setParamReal(apvts, SynthParamIDs::filterDrive, 2.05f);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    const int total = static_cast<int>(0.55 * kSampleRate);
    juce::AudioBuffer<float> acc(1, total);
    acc.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(120)), 0);
    int pos = 0;
    for (int step = 0; step < 64 && pos < total; ++step)
    {
        setParamReal(apvts, SynthParamIDs::filterCutoff, 180.0f + static_cast<float>(step) * 95.0f);
        block.clear();
        proc.processBlock(block, midi);
        const int n = juce::jmin(block.getNumSamples(), total - pos);
        for (int i = 0; i < n; ++i)
            acc.setSample(0, pos + i, (block.getSample(0, i) + block.getSample(1, i)) * 0.5f);
        pos += n;
    }
    return acc;
}

float measureFilterScrapeZipperDb(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    setParamReal(apvts, SynthParamIDs::filterDrive, 2.0f);
    setParam01(apvts, SynthParamIDs::filterResonance, 0.82f);
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 36, static_cast<juce::uint8>(120)), 0);
    float worst = 0.0f;
    float prev = 0.0f;
    for (int step = 0; step < 80; ++step)
    {
        setParamReal(apvts, SynthParamIDs::filterCutoff, 180.0f + static_cast<float>(step) * 95.0f);
        block.clear();
        proc.processBlock(block, midi);
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const float s = (block.getSample(0, i) + block.getSample(1, i)) * 0.5f;
            const float delta = std::abs(s - prev);
            worst = juce::jmax(worst, delta);
            prev = s;
        }
    }
    return worst > 1.0e-9f ? juce::Decibels::gainToDecibels(worst) : -120.0f;
}

float measureResonanceZipperDb(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::filterCutoff, 620.0f);
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    setParamReal(apvts, SynthParamIDs::filterDrive, 1.75f);
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 42, static_cast<juce::uint8>(110)), 0);
    float worst = 0.0f;
    float prev = 0.0f;
    for (int step = 0; step < 80; ++step)
    {
        setParam01(apvts, SynthParamIDs::filterResonance, static_cast<float>(step) / 79.0f);
        block.clear();
        proc.processBlock(block, midi);
        for (int i = 0; i < block.getNumSamples(); ++i)
        {
            const float s = (block.getSample(0, i) + block.getSample(1, i)) * 0.5f;
            const float delta = std::abs(s - prev);
            worst = juce::jmax(worst, delta);
            prev = s;
        }
    }
    return worst > 1.0e-9f ? juce::Decibels::gainToDecibels(worst) : -120.0f;
}

double measureCpuPercentOneVoice(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 40, static_cast<juce::uint8>(110)), 0);

    for (int w = 0; w < 40; ++w)
        proc.processBlock(block, midi);

    const int iterations = 4000;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i)
        proc.processBlock(block, midi);
    auto t1 = std::chrono::steady_clock::now();
    const double sec = std::chrono::duration<double>(t1 - t0).count();
    const double audioSec = static_cast<double>(iterations * kBlockSize) / kSampleRate;
    return 100.0 * sec / audioSec;
}

void initTrapStackStress(MoogVoyagerAudioProcessor& proc)
{
    initDrySaw(proc);
    auto& apvts = proc.getApvts();
    setParamReal(apvts, SynthParamIDs::osc1Level, 0.82f);
    setParamReal(apvts, SynthParamIDs::osc2Level, 0.76f);
    setChoiceIndex(apvts, SynthParamIDs::osc2Wave, 0);
    setParamReal(apvts, SynthParamIDs::osc3Level, 0.71f);
    setChoiceIndex(apvts, SynthParamIDs::osc3Wave, 3);
    setParamReal(apvts, SynthParamIDs::subOscLevel, 0.55f);
    setParamReal(apvts, SynthParamIDs::noiseLevel, 0.14f);
    setParamReal(apvts, SynthParamIDs::noisePink, 1.0f);
    setParamReal(apvts, SynthParamIDs::filterCutoff, 3200.0f);
    setParamReal(apvts, SynthParamIDs::filterResonance, 0.58f);
    setParamReal(apvts, SynthParamIDs::filterDrive, 1.65f);
    setParamReal(apvts, SynthParamIDs::mixerDrive, 1.22f);
}

double measureCpuPercentTrapStackBlock(MoogVoyagerAudioProcessor& proc)
{
    initTrapStackStress(proc);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 45, static_cast<juce::uint8>(118)), 0);

    for (int w = 0; w < 40; ++w)
        proc.processBlock(block, midi);

    const int iterations = 4000;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i)
        proc.processBlock(block, midi);
    auto t1 = std::chrono::steady_clock::now();
    const double sec = std::chrono::duration<double>(t1 - t0).count();
    const double audioSec = static_cast<double>(iterations * kBlockSize) / kSampleRate;
    return 100.0 * sec / audioSec;
}

float measureSawAliasAtSampleRate(double sampleRate)
{
    MoogVoyagerAudioProcessor proc;
    initDrySaw(proc);
    const int sawNote = 88;
    constexpr int blockSize = 512;
    proc.setPlayConfigDetails(0, 2, sampleRate, blockSize);
    proc.prepareToPlay(sampleRate, blockSize);
    const int totalSamples = static_cast<int>(1.0 * sampleRate);
    juce::AudioBuffer<float> acc(1, totalSamples);
    acc.clear();
    juce::AudioBuffer<float> block(2, blockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, sawNote, static_cast<juce::uint8>(110)), 0);
    int pos = 0;
    while (pos < totalSamples)
    {
        const int n = juce::jmin(blockSize, totalSamples - pos);
        block.clear();
        juce::MidiBuffer slice;
        for (const auto metadata : midi)
        {
            const int t = metadata.samplePosition;
            if (t >= pos && t < pos + n)
                slice.addEvent(metadata.getMessage(), t - pos);
        }
        proc.processBlock(block, slice);
        for (int i = 0; i < n; ++i)
            acc.setSample(0, pos + i, (block.getSample(0, i) + block.getSample(1, i)) * 0.5f);
        pos += n;
    }
    return aliasPeakDbfs(acc, fundamentalHzFromMidi(sawNote), sampleRate);
}

void normalizePeakAtMost(juce::AudioBuffer<float>& mono, float targetPeakDbfs = -0.5f)
{
    const float targetGain = juce::Decibels::decibelsToGain(targetPeakDbfs);
    float peak = 0.0f;
    for (int i = 0; i < mono.getNumSamples(); ++i)
        peak = juce::jmax(peak, std::abs(mono.getSample(0, i)));
    if (peak > targetGain + 1.0e-9f)
    {
        const float scale = targetGain / peak;
        for (int i = 0; i < mono.getNumSamples(); ++i)
            mono.setSample(0, i, mono.getSample(0, i) * scale);
    }
}

bool writeWav(const juce::File& file, const juce::AudioBuffer<float>& monoIn)
{
    juce::AudioBuffer<float> mono(1, monoIn.getNumSamples());
    mono.copyFrom(0, 0, monoIn, 0, 0, monoIn.getNumSamples());
    normalizePeakAtMost(mono, -1.0f);

    file.getParentDirectory().createDirectory();
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
    if (stream == nullptr)
        return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream.get(), kSampleRate, 1, 24, {}, 0));
    if (writer == nullptr)
        return false;
    stream.release();
    const float* chans[1] = { mono.getReadPointer(0) };
    return writer->writeFromFloatArrays(chans, 1, mono.getNumSamples());
}
} // namespace

int main(int argc, char** argv)
{
    juce::File outRoot = juce::File::getCurrentWorkingDirectory()
                             .getChildFile("docs")
                             .getChildFile("elite-pass")
                             .getChildFile("VVoyager");
    if (argc >= 2)
        outRoot = juce::File(argv[1]);
    else if (!outRoot.isDirectory())
        outRoot = juce::File::getCurrentWorkingDirectory()
                      .getParentDirectory()
                      .getChildFile("docs")
                      .getChildFile("elite-pass")
                      .getChildFile("VVoyager");

    MoogVoyagerAudioProcessor proc;

    const int sawNote = 88; // ~ E5, harsh alias visibility
    resetVoiceState(proc);
    initDrySaw(proc);
    auto sawBuf = renderHoldNote(proc, sawNote, 1.0);
    assertDominantMidiMatches(sawNote, sawBuf, "saw");
    const float sawAlias = aliasPeakDbfs(sawBuf, fundamentalHzFromMidi(sawNote), kSampleRate);

    resetVoiceState(proc);
    initSubOnly(proc);
    const int subNote = 40;
    auto subBuf = renderHoldNote(proc, subNote, 1.0);
    assertDominantHzNear(static_cast<double>(fundamentalHzFromMidi(subNote)) * 0.5, subBuf, "sub osc");
    const float subAlias =
        aliasPeakDbfs(subBuf, fundamentalHzFromMidi(subNote) * 0.5f, kSampleRate);

    resetVoiceState(proc);
    initPulseOnly(proc);
    constexpr int kPulseNote = 76;
    auto pulseBuf = renderHoldNote(proc, kPulseNote, 1.0);
    assertDominantMidiMatches(kPulseNote, pulseBuf, "pulse");
    const float pulseAlias = aliasPeakDbfs(pulseBuf, fundamentalHzFromMidi(kPulseNote), kSampleRate);

    resetVoiceState(proc);
    initTriangleOnly(proc);
    constexpr int kTriNote = 85;
    auto triBuf = renderHoldNote(proc, kTriNote, 1.0);
    assertDominantMidiMatches(kTriNote, triBuf, "triangle");
    const float triAlias = aliasPeakDbfs(triBuf, fundamentalHzFromMidi(kTriNote), kSampleRate);

    resetVoiceState(proc);
    const float clickDb = measureClickPeakDb(proc);
    const float filterPeak = measureFilterRunawayDb(proc);
    const float zipperDb = measureZipperDb(proc);
    const float resonanceZipperDb = measureResonanceZipperDb(proc);
    const float filterScrapeZipperDb = measureFilterScrapeZipperDb(proc);
    const double cpuPct = measureCpuPercentOneVoice(proc);
  resetVoiceState(proc);
    const double cpuTrapStack = measureCpuPercentTrapStackBlock(proc);

    const float sawAlias441 = measureSawAliasAtSampleRate(44100.0);
    const float sawAlias480 = sawAlias;
    const float sawAlias960 = measureSawAliasAtSampleRate(96000.0);

    writeWav(outRoot.getChildFile("demo_saw.wav"), sawBuf);
    writeWav(outRoot.getChildFile("demo_sub.wav"), subBuf);
    writeWav(outRoot.getChildFile("demo_pulse.wav"), pulseBuf);
    writeWav(outRoot.getChildFile("demo_triangle.wav"), triBuf);
    auto zipperBuf = renderCutoffZipperStress(proc);
    writeWav(outRoot.getChildFile("demo_zipper.wav"), zipperBuf);
    auto resZipperBuf = renderResonanceZipperStress(proc);
    writeWav(outRoot.getChildFile("demo_resonance_zipper.wav"), resZipperBuf);
    auto clickDemo = renderRetriggerClickDemo(proc);
    writeWav(outRoot.getChildFile("demo_retrigger_click.wav"), clickDemo);
    auto scrapeBuf = renderFilterScrapeStress(proc);
    writeWav(outRoot.getChildFile("demo_filter_scrape.wav"), scrapeBuf);

    std::cout << "{\n";
    std::cout << "  \"sampleRateHz\": " << kSampleRate << ",\n";
    std::cout << "  \"blockSize\": " << kBlockSize << ",\n";
    std::cout << "  \"sawOutputPeakDbfs\": " << peakDbfs(sawBuf) << ",\n";
    std::cout << "  \"sawAliasPeakDbfs\": " << sawAlias << ",\n";
    std::cout << "  \"subOscAliasPeakDbfs\": " << subAlias << ",\n";
    std::cout << "  \"pulseAliasPeakDbfs\": " << pulseAlias << ",\n";
    std::cout << "  \"triangleAliasPeakDbfs\": " << triAlias << ",\n";
    std::cout << "  \"retriggerClickPeakDbfs\": " << clickDb << ",\n";
    std::cout << "  \"filterHighResPeakDbfs\": " << filterPeak << ",\n";
    std::cout << "  \"cutoffZipperDeltaDbfs\": " << zipperDb << ",\n";
    std::cout << "  \"resonanceZipperDeltaDbfs\": " << resonanceZipperDb << ",\n";
    std::cout << "  \"filterScrapeZipperDeltaDbfs\": " << filterScrapeZipperDb << ",\n";
    std::cout << "  \"cpuPercentOneVoice\": " << cpuPct << ",\n";
    std::cout << "  \"cpuPercentTrapStackBlock\": " << cpuTrapStack << ",\n";
    std::cout << "  \"sawAliasBySampleRateHz\": {\n";
    std::cout << "    \"44100\": " << sawAlias441 << ",\n";
    std::cout << "    \"48000\": " << sawAlias480 << ",\n";
    std::cout << "    \"96000\": " << sawAlias960 << "\n";
    std::cout << "  }\n";
    std::cout << "}\n";

    return 0;
}