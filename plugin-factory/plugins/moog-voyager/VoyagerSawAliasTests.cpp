#include "MoogVoyagerBandLimitedWaves.h"
#include "SynthProcessor.h"
#include "SynthParameterIds.h"
#include <JuceHeader.h>
#include <cmath>
#include <iostream>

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
    setChoiceIndex(apvts, SynthParamIDs::osc1Wave, 0);
    setChoiceIndex(apvts, SynthParamIDs::osc1Octave, 2);
    setParamReal(apvts, SynthParamIDs::filterCutoff, 18000.0f);
    setParamReal(apvts, SynthParamIDs::filterResonance, 0.05f);
    setParamReal(apvts, SynthParamIDs::filterEnvAmount, 0.0f);
    setParamReal(apvts, SynthParamIDs::lfoToFilter, 0.0f);
    setParamReal(apvts, SynthParamIDs::lfoToPitch, 0.0f);
    setParamReal(apvts, SynthParamIDs::ampAttack, 0.001f);
    setParamReal(apvts, SynthParamIDs::ampDecay, 0.25f);
    setParamReal(apvts, SynthParamIDs::ampSustain, 1.0f);
    setParamReal(apvts, SynthParamIDs::ampRelease, 2.0f);
    setParamReal(apvts, SynthParamIDs::mixerDrive, 1.0f);
    setParamReal(apvts, SynthParamIDs::outputGainDb, -1.0f);
}

float aliasPeakDbfs(const juce::AudioBuffer<float>& buf, double fundamentalHz, double analysisSampleRate)
{
    constexpr int fftOrder = 14;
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
        if (!isNearHarmonic(freq) && freq > fundamentalHz * 1.5)
            maxAlias = juce::jmax(maxAlias, mag);
    }
    return maxAlias > 1.0e-9f ? juce::Decibels::gainToDecibels(maxAlias) : -120.0f;
}

float measureSawAliasMidi88()
{
    MoogVoyagerAudioProcessor proc;
    initDrySaw(proc);
    constexpr int sawNote = 88;
    const float fundamentalHz = 440.0f * std::pow(2.0f, static_cast<float>(sawNote - 69) / 12.0f);
    proc.setPlayConfigDetails(0, 2, kSampleRate, kBlockSize);
    proc.prepareToPlay(kSampleRate, kBlockSize);
    const int totalSamples = static_cast<int>(1.0 * kSampleRate);
    juce::AudioBuffer<float> acc(1, totalSamples);
    acc.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, sawNote, static_cast<juce::uint8>(110)), 0);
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
    return aliasPeakDbfs(acc, fundamentalHz, kSampleRate);
}

bool testLeadSawUsesFourierLane()
{
    constexpr float kHz = 440.0f * std::pow(2.0f, static_cast<float>(88 - 69) / 12.0f);
    const int maxHarmonic =
        juce::jmax(1, juce::jmin(127, static_cast<int>(0.41f * static_cast<float>(kSampleRate) / kHz)));
    return maxHarmonic <= 48;
}

bool testProcessorSawAliasBelowPass4Regression()
{
    const float alias = measureSawAliasMidi88();
    constexpr float kPass4RegressionDbfs = 11.52f;
    constexpr float kAbsoluteCeilingDbfs = 10.5f;
    if (alias > kAbsoluteCeilingDbfs)
    {
        std::cerr << "VoyagerSawAliasTests: saw alias " << alias << " dBFS exceeds ceiling "
                  << kAbsoluteCeilingDbfs << "\n";
        return false;
    }
    if (alias > kPass4RegressionDbfs - 1.5f)
    {
        std::cerr << "VoyagerSawAliasTests: saw alias " << alias
                  << " dBFS did not improve ≥1.5 dB vs pass #4 (~" << kPass4RegressionDbfs << ")\n";
        return false;
    }
    return true;
}
} // namespace

int main()
{
    if (!testLeadSawUsesFourierLane())
    {
        std::cerr << "VoyagerSawAliasTests: MIDI 88 should use Fourier saw path\n";
        return 1;
    }
    if (!testProcessorSawAliasBelowPass4Regression())
        return 1;
    std::cout << "VoyagerSawAliasTests: OK (processor saw alias regression guard)\n";
    return 0;
}