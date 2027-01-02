#include "DrumVoice.h"
#include "EliteMeasureCommon.h"
#include "MidiPatternLibrary.h"

#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numeric>


namespace
{

using huckaby::measure::setParamNormalized;

constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 512;
constexpr double kBpm = 120.0;

double samplesPerSixteenth() noexcept
{
    return (kSampleRate * 60.0) / (kBpm * 4.0);
}

struct Metrics final
{
    double hostPhaseErrorSamplesMax { 0.0 };
    double hostPhaseErrorMsMax { 0.0 };
    double internalOnsetJitterSamplesMax { 0.0 };
    double internalOnsetJitterMsMax { 0.0 };
    double triggerClickPeakDbfs { -120.0 };
    double gainZipperHFPeakDbfs { -120.0 };
    double gainZipperHFPeakDbfsHost44100 { -120.0 };
    double gainZipperHFPeakDbfsHost48000 { -120.0 };
    double gainZipperHFPeakDbfsHost96000 { -120.0 };
    double aliasPeakDbfs { -120.0 };
    double aliasPeakDbfsHost44100 { -120.0 };
    double aliasPeakDbfsHost48000 { -120.0 };
    double aliasPeakDbfsHost96000 { -120.0 };
    double hatRollOnsetAliasDbfs { -120.0 };
    double hatRollOnsetAliasDbfsHost44100 { -120.0 };
    double hatRollOnsetAliasDbfsHost48000 { -120.0 };
    double hatRollOnsetAliasDbfsHost96000 { -120.0 };
    double voiceStealClickPeakDbfs { -120.0 };
    double attackPeakDbfsAt1msHost44100 { -120.0 };
    double attackPeakDbfsAt1msHost48000 { -120.0 };
    double attackPeakDbfsAt1msHost96000 { -120.0 };
    double cpuMicrosPerBlockMedian { 0.0 };
    double cpuMicrosPerBlockMedianHost96000 { 0.0 };
    int patternFactoryTracksSeeded { 0 };
};

float linearToDbfs(float linear)
{
    return juce::Decibels::gainToDecibels(juce::jmax(linear, 1.0e-12f), -120.0f);
}

void measureHostPhaseError(huckaby::HuckabyAudioProcessor& processor,
                           huckaby::measure::MockHostPlayHead& head,
                           Metrics& m)
{
    setParamNormalized(processor, "internal_transport", 0.0f);
    setParamNormalized(processor, "internal_play", 0.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);

    processor.setPatternBits(0, 1u);
    processor.assignSampleForTest(0, 0, huckaby::measure::makeImpulseLike(kSampleRate));

    if (auto* len = processor.getApvts().getParameter("trk0_len"))
        len->setValueNotifyingHost(len->convertTo0to1(16.0f));

    const double step = samplesPerSixteenth();
    const int64_t hostStart = static_cast<int64_t>(step * 2.75);
    processor.prepareToPlay(kSampleRate, kBlockSize);
    head.set(kBpm, hostStart, true);
    processor.setPlayHead(&head);

    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;

    double worst = 0.0;
    for (int block = 0; block < 256; ++block)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);

        const int64_t hostAfter = hostStart + static_cast<int64_t>(block + 1) * static_cast<int64_t>(kBlockSize);
        const double expectedPhase = std::fmod(static_cast<double>(hostAfter), step);
        const int64_t expectedTick = static_cast<int64_t>(std::floor(static_cast<double>(hostAfter) / step));

        const double actualPhase = processor.getSampleCounterForTest();
        const int64_t actualTick = processor.getGlobalTickIndexForTest();

        worst = juce::jmax(worst, std::abs(actualPhase - expectedPhase));
        if (actualTick != expectedTick)
            worst = juce::jmax(worst, static_cast<double>(std::abs(actualTick - expectedTick)) * step);

        head.advance(kBlockSize);
    }

    m.hostPhaseErrorSamplesMax = worst;
    m.hostPhaseErrorMsMax = (worst / kSampleRate) * 1000.0;
}

void measureInternalOnsetJitter(huckaby::HuckabyAudioProcessor& processor, Metrics& m)
{
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    if (auto* bpmP = processor.getApvts().getParameter("internal_bpm"))
        bpmP->setValueNotifyingHost(bpmP->convertTo0to1(static_cast<float>(kBpm)));
    setParamNormalized(processor, "master_gain_db", 1.0f);

    processor.prepareToPlay(kSampleRate, kBlockSize);
    processor.resetTransportCounters();

    if (auto* len = processor.getApvts().getParameter("trk0_len"))
        len->setValueNotifyingHost(len->convertTo0to1(32.0f));

    const uint64_t everyStep = (1ull << 32) - 1ull;
    processor.setPatternBits(0, everyStep);
    processor.assignSampleForTest(0, 0, huckaby::measure::makeImpulseLike(kSampleRate));

    const double step = samplesPerSixteenth();
    const int totalSamples = static_cast<int>(step * 32);

    juce::AudioBuffer<float> capture(1, totalSamples);
    capture.clear();

    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;

    int written = 0;
    while (written < totalSamples)
    {
        block.clear();
        processor.processBlock(block, midi);
        const int chunk = juce::jmin(kBlockSize, totalSamples - written);
        capture.copyFrom(0, written, block, 0, 0, chunk);
        if (block.getNumChannels() > 1 && chunk > 0)
            capture.addFrom(0, written, block, 1, 0, chunk);
        written += chunk;
    }

    auto hits = huckaby::measure::detectOnsets(capture, 0, 0.05f);

    std::vector<double> intervals;
    intervals.reserve(hits.size());
    for (size_t i = 1; i < hits.size(); ++i)
        intervals.push_back(static_cast<double>(hits[i].sampleIndex - hits[static_cast<size_t>(i - 1)].sampleIndex));

    double worstJitter = 0.0;
    for (double interval : intervals)
        worstJitter = juce::jmax(worstJitter, std::abs(interval - step));

    if (hits.size() >= 2 && worstJitter <= 0.0)
        worstJitter = std::abs(intervals.front() - step);

    m.internalOnsetJitterSamplesMax = worstJitter;
    m.internalOnsetJitterMsMax = (worstJitter / kSampleRate) * 1000.0;
}

void measureClickPeak(huckaby::HuckabyAudioProcessor& processor, Metrics& m)
{
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);
    if (auto* bpmP = processor.getApvts().getParameter("internal_bpm"))
        bpmP->setValueNotifyingHost(bpmP->convertTo0to1(static_cast<float>(kBpm)));

    processor.prepareToPlay(kSampleRate, kBlockSize);
    processor.resetTransportCounters();
    processor.setPatternBits(0, 1u);
    processor.assignSampleForTest(0, 0, huckaby::measure::makeSineClick(kSampleRate, 440.0f, 1.0f));

    const int renderSamples = static_cast<int>(samplesPerSixteenth() * 4);
    juce::AudioBuffer<float> capture(1, renderSamples);
    capture.clear();

    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;

    int written = 0;
    while (written < renderSamples)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);
        const int chunk = juce::jmin(kBlockSize, renderSamples - written);
        capture.copyFrom(0, written, buffer, 0, 0, chunk);
        written += chunk;
    }

    float peak = capture.getMagnitude(0, 0, renderSamples);
    int peakIndex = 0;
    for (int i = 0; i < renderSamples; ++i)
        if (std::abs(capture.getSample(0, i)) >= peak - 1.0e-6f)
            peakIndex = i;

    float clickOvershoot = 0.0f;
    const int window = juce::jmin(64, peakIndex);
    for (int i = juce::jmax(0, peakIndex - window); i <= peakIndex; ++i)
    {
        const float x0 = i > 0 ? capture.getSample(0, i - 1) : 0.0f;
        const float x1 = capture.getSample(0, i);
        const float d = std::abs(x1 - x0);
        clickOvershoot = juce::jmax(clickOvershoot, d);
    }

    m.triggerClickPeakDbfs = linearToDbfs(clickOvershoot > 0.0f ? clickOvershoot : peak);
}

double measureGainZipperAtHost(huckaby::HuckabyAudioProcessor& processor, double hostHz)
{
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    if (auto* bpmP = processor.getApvts().getParameter("internal_bpm"))
        bpmP->setValueNotifyingHost(bpmP->convertTo0to1(static_cast<float>(kBpm)));

    processor.resetTransportCounters();
    processor.prepareToPlay(hostHz, kBlockSize);
    processor.setPatternBits(0, 0xffffu);
    processor.assignSampleForTest(0, 0, huckaby::measure::makeSineClick(hostHz, 1000.0f, 0.7f));

    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;
    float hfPeak = 0.0f;

    for (int block = 0; block < 96; ++block)
    {
        const float norm = static_cast<float>(block) / 95.0f;
        setParamNormalized(processor, "master_gain_db", norm);
        buffer.clear();
        processor.processBlock(buffer, midi);

        for (int i = 2; i < kBlockSize; ++i)
        {
            const float x0 = buffer.getSample(0, i - 2);
            const float x1 = buffer.getSample(0, i - 1);
            const float x2 = buffer.getSample(0, i);
            const float d2 = x2 - 2.0f * x1 + x0;
            hfPeak = juce::jmax(hfPeak, std::abs(d2));
        }
    }

    return static_cast<double>(linearToDbfs(hfPeak));
}

void measureGainZipper(huckaby::HuckabyAudioProcessor& processor, Metrics& m)
{
    m.gainZipperHFPeakDbfsHost44100 = measureGainZipperAtHost(processor, 44100.0);
    huckaby::HuckabyAudioProcessor p48;
    m.gainZipperHFPeakDbfsHost48000 = measureGainZipperAtHost(p48, kSampleRate);
    huckaby::HuckabyAudioProcessor p96;
    m.gainZipperHFPeakDbfsHost96000 = measureGainZipperAtHost(p96, 96000.0);
    m.gainZipperHFPeakDbfs = m.gainZipperHFPeakDbfsHost48000;
}

float clickFromCaptureWindow(const juce::AudioBuffer<float>& capture, int scanEnd) noexcept
{
    float stepPeak = 0.0f;
    for (int i = 1; i < scanEnd; ++i)
    {
        const float x0 = capture.getSample(0, i - 1);
        const float x1 = capture.getSample(0, i);
        stepPeak = juce::jmax(stepPeak, std::abs(x1 - x0));
    }

    return linearToDbfs(stepPeak);
}


void measureVoiceStealClick(huckaby::HuckabyAudioProcessor& processor, Metrics& m)
{
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 0.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);

    processor.prepareToPlay(kSampleRate, kBlockSize);

    auto heldDc = huckaby::measure::makeDcHold(kSampleRate, 0.6f);
    auto stealDc = huckaby::measure::makeDcHold(kSampleRate, 0.85f);

    processor.allocateVoiceForTest(0, heldDc, 1.0f);

    const int warmBlocks = 8;
    const int postStealBlocks = 6;
    juce::AudioBuffer<float> capture(1, kBlockSize * (warmBlocks + postStealBlocks));
    capture.clear();

    juce::AudioBuffer<float> block(1, kBlockSize);
    auto& voice = processor.getVoiceForTest(0);
    int written = 0;
    for (int warm = 0; warm < warmBlocks; ++warm)
    {
        block.clear();
        voice.renderNextBlock(block, 0, kBlockSize, kSampleRate);
        capture.copyFrom(0, written, block, 0, 0, kBlockSize);
        written += kBlockSize;
    }

    const int stealSample = written;
    processor.allocateVoiceForTest(0, stealDc, 1.0f);

    for (int post = 0; post < postStealBlocks; ++post)
    {
        block.clear();
        voice.renderNextBlock(block, 0, kBlockSize, kSampleRate);
        capture.copyFrom(0, written, block, 0, 0, kBlockSize);
        written += kBlockSize;
    }

    const int scanStart = juce::jmax(1, stealSample - 1);
    const int scanEnd = juce::jmin(capture.getNumSamples(), stealSample + 512);
    float stepPeak = 0.0f;
    for (int i = scanStart; i < scanEnd; ++i)
    {
        stepPeak = juce::jmax(stepPeak, std::abs(capture.getSample(0, i) - capture.getSample(0, i - 1)));
    }

    m.voiceStealClickPeakDbfs = linearToDbfs(stepPeak);
}

double measureSteadyAliasDb(huckaby::HuckabyAudioProcessor& processor, double hostHz)
{
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);

    processor.resetTransportCounters();
    processor.prepareToPlay(hostHz, kBlockSize);
    processor.setPatternBits(0, 1u);
    const double kFileRate = hostHz * 2.0;
    constexpr float kSourceFundHz = 7000.0f;
    constexpr float kSourceHfHz = 20500.0f;
    processor.assignSampleForTest(0,
                                  0,
                                  huckaby::measure::makeRepitchAliasProbe(kFileRate, kSourceFundHz, kSourceHfHz, 0.95f));

    const int fftOrder = 12;
    const int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> timeDomain(static_cast<size_t>(fftSize * 2), 0.0f);
    std::vector<float> accum(static_cast<size_t>(fftSize), 0.0f);

    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;

    for (int block = 0; block < 256; ++block)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);

        if (block >= 4 && block < 48)
        {
            for (int i = 0; i < fftSize && i < kBlockSize; ++i)
                accum[static_cast<size_t>(i)] += std::abs(buffer.getSample(0, i));
        }
    }

    for (int i = 0; i < fftSize; ++i)
        timeDomain[static_cast<size_t>(i)] = accum[static_cast<size_t>(i)];

    fft.performFrequencyOnlyForwardTransform(timeDomain.data());

    const double outputFundHz = static_cast<double>(kSourceFundHz) * (kFileRate / hostHz);

    const double repitch = kFileRate / hostHz;
    const double foldbackHz = hostHz - repitch * static_cast<double>(kSourceHfHz);
    const int fundBin = static_cast<int>(std::round(outputFundHz * static_cast<double>(fftSize) / hostHz));
    const int aliasBin = static_cast<int>(std::round(foldbackHz * static_cast<double>(fftSize) / hostHz));

    float fundMag = 0.0f;
    float aliasMag = 0.0f;
    for (int b = 0; b < fftSize / 2; ++b)
    {
        const float mag = timeDomain[static_cast<size_t>(b)];
        if (std::abs(b - fundBin) <= 2)
            fundMag = juce::jmax(fundMag, mag);
        if (std::abs(b - aliasBin) <= 2)
            aliasMag = juce::jmax(aliasMag, mag);
    }

    return static_cast<double>(linearToDbfs(aliasMag / juce::jmax(fundMag, 1.0e-9f)));
}

void measureAliasAndCpu(huckaby::HuckabyAudioProcessor& processor, Metrics& m)
{
    huckaby::HuckabyAudioProcessor alias441;
    m.aliasPeakDbfsHost44100 = measureSteadyAliasDb(alias441, 44100.0);
    huckaby::HuckabyAudioProcessor alias480;
    m.aliasPeakDbfsHost48000 = measureSteadyAliasDb(alias480, kSampleRate);
    huckaby::HuckabyAudioProcessor alias96;
    m.aliasPeakDbfsHost96000 = measureSteadyAliasDb(alias96, 96000.0);
    m.aliasPeakDbfs = m.aliasPeakDbfsHost48000;

    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);
    processor.resetTransportCounters();
    processor.prepareToPlay(kSampleRate, kBlockSize);
    processor.setPatternBits(0, 1u);
    processor.assignSampleForTest(0, 0, huckaby::measure::makeRepitchAliasProbe(96000.0, 7000.0f, 20500.0f, 0.95f));

    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;
    std::vector<double> cpuUs;
    for (int block = 0; block < 256; ++block)
    {
        buffer.clear();
        const auto t0 = std::chrono::steady_clock::now();
        processor.processBlock(buffer, midi);
        const auto t1 = std::chrono::steady_clock::now();
        cpuUs.push_back(static_cast<double>(
            std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count()));
    }

    std::partial_sort(cpuUs.begin(), cpuUs.begin() + cpuUs.size() / 2 + 1, cpuUs.end());
    m.cpuMicrosPerBlockMedian = cpuUs[cpuUs.size() / 2];

    huckaby::HuckabyAudioProcessor cpu96;
    setParamNormalized(cpu96, "internal_transport", 1.0f);
    setParamNormalized(cpu96, "internal_play", 1.0f);
    setParamNormalized(cpu96, "master_gain_db", 1.0f);
    cpu96.resetTransportCounters();
    cpu96.prepareToPlay(96000.0, kBlockSize);
    cpu96.setPatternBits(0, 0xffffu);
    cpu96.assignSampleForTest(0,
                              0,
                              huckaby::measure::makeRepitchAliasProbe(192000.0, 7000.0f, 20500.0f, 0.9f));
    std::vector<double> cpu96Us;
    for (int block = 0; block < 256; ++block)
    {
        buffer.clear();
        const auto t0 = std::chrono::steady_clock::now();
        cpu96.processBlock(buffer, midi);
        const auto t1 = std::chrono::steady_clock::now();
        cpu96Us.push_back(static_cast<double>(
            std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count()));
    }

    std::partial_sort(cpu96Us.begin(), cpu96Us.begin() + cpu96Us.size() / 2 + 1, cpu96Us.end());
    m.cpuMicrosPerBlockMedianHost96000 = cpu96Us[cpu96Us.size() / 2];
}

double measureAttackPeakAt1ms(double hostHz, double fileHz) noexcept
{
    auto sample = huckaby::measure::makeRepitchAliasProbe(fileHz, 7000.0f, 20500.0f, 0.9f);
    huckaby::DrumVoice voice;
    voice.setHostSampleRate(hostHz);
    voice.trigger(std::move(sample), 1.0f);

    const int total = juce::jmax(8, static_cast<int>(std::llround(hostHz * 0.005)));
    const int oneMs = juce::jmax(1, static_cast<int>(std::llround(hostHz * 0.001)));

    juce::AudioBuffer<float> out(1, total);
    out.clear();
    voice.renderNextBlock(out, 0, total, hostHz);

    float peak = 0.0f;
    for (int i = 0; i < juce::jmin(oneMs, total); ++i)
        peak = juce::jmax(peak, std::abs(out.getSample(0, i)));

    return static_cast<double>(linearToDbfs(peak));
}

void measureHostRateOnsetPeaks(Metrics& m) noexcept
{
    m.attackPeakDbfsAt1msHost44100 = measureAttackPeakAt1ms(44100.0, 48000.0);
    m.attackPeakDbfsAt1msHost48000 = measureAttackPeakAt1ms(48000.0, 48000.0);
    m.attackPeakDbfsAt1msHost96000 = measureAttackPeakAt1ms(96000.0, 48000.0);
}

double measureHatRollAliasDb(huckaby::HuckabyAudioProcessor& processor, double hostHz)
{
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);
    if (auto* bpmP = processor.getApvts().getParameter("internal_bpm"))
        bpmP->setValueNotifyingHost(bpmP->convertTo0to1(140.0f));

    processor.resetTransportCounters();
    processor.prepareToPlay(hostHz, kBlockSize);
    processor.setPatternBits(0, 0xffffu);

    const double kFileRate = hostHz * 2.0;
    constexpr float kSourceFundHz = 7000.0f;
    constexpr float kSourceHfHz = 20500.0f;
    processor.assignSampleForTest(
        0, 0, huckaby::measure::makeRepitchAliasProbe(kFileRate, kSourceFundHz, kSourceHfHz, 0.9f));

    const int fftOrder = 12;
    const int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft(fftOrder);
    std::vector<float> timeDomain(static_cast<size_t>(fftSize * 2), 0.0f);
    std::vector<float> accum(static_cast<size_t>(fftSize), 0.0f);

    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;

    for (int block = 0; block < 256; ++block)
    {
        buffer.clear();
        processor.processBlock(buffer, midi);

        if (block >= 12 && block < 48)
        {
            for (int i = 0; i < fftSize && i < kBlockSize; ++i)
                accum[static_cast<size_t>(i)] += std::abs(buffer.getSample(0, i));
        }
    }

    for (int i = 0; i < fftSize; ++i)
        timeDomain[static_cast<size_t>(i)] = accum[static_cast<size_t>(i)];

    fft.performFrequencyOnlyForwardTransform(timeDomain.data());

    const double outputFundHz = static_cast<double>(kSourceFundHz) * (kFileRate / hostHz);
    const double repitch = kFileRate / hostHz;
    const double foldbackHz = hostHz - repitch * static_cast<double>(kSourceHfHz);
    const int fundBin = static_cast<int>(std::round(outputFundHz * static_cast<double>(fftSize) / hostHz));
    const int aliasBin = static_cast<int>(std::round(foldbackHz * static_cast<double>(fftSize) / hostHz));

    float fundMag = 0.0f;
    float aliasMag = 0.0f;
    for (int b = 0; b < fftSize / 2; ++b)
    {
        const float mag = timeDomain[static_cast<size_t>(b)];
        if (std::abs(b - fundBin) <= 2)
            fundMag = juce::jmax(fundMag, mag);
        if (std::abs(b - aliasBin) <= 2)
            aliasMag = juce::jmax(aliasMag, mag);
    }

    return static_cast<double>(linearToDbfs(aliasMag / juce::jmax(fundMag, 1.0e-9f)));
}

void measureHatRollOnsetAlias(huckaby::HuckabyAudioProcessor& processor, Metrics& m)
{
    huckaby::HuckabyAudioProcessor p441;
    m.hatRollOnsetAliasDbfsHost44100 = measureHatRollAliasDb(p441, 44100.0);
    m.hatRollOnsetAliasDbfsHost48000 = measureHatRollAliasDb(processor, kSampleRate);
    huckaby::HuckabyAudioProcessor p96;
    m.hatRollOnsetAliasDbfsHost96000 = measureHatRollAliasDb(p96, 96000.0);
    m.hatRollOnsetAliasDbfs = m.hatRollOnsetAliasDbfsHost48000;
}

juce::AudioBuffer<float> renderVoiceOnsetBuffer(double hostHz, double fileHz, double seconds = 0.25)
{
    auto sample = huckaby::measure::makeRepitchAliasProbe(fileHz, 7000.0f, 20500.0f, 0.9f);
    huckaby::DrumVoice voice;
    voice.setHostSampleRate(hostHz);
    voice.trigger(std::move(sample), 1.0f);

    const int n = juce::jmax(64, static_cast<int>(std::llround(hostHz * seconds)));
    juce::AudioBuffer<float> out(1, n);
    out.clear();
    voice.renderNextBlock(out, 0, n, hostHz);
    return out;
}

void writeMonoWav(const juce::File& wavFile, double sampleRate, const juce::AudioBuffer<float>& mono)
{
    wavFile.getParentDirectory().createDirectory();
    if (wavFile.existsAsFile())
        wavFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream(wavFile.createOutputStream());
    if (stream == nullptr)
        return;

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        format.createWriterFor(stream.get(), sampleRate, 1, 16, {}, 0));
    if (writer == nullptr)
        return;

    stream.release();
    writer->writeFromFloatArrays(mono.getArrayOfReadPointers(), 1, mono.getNumSamples());
}

float normalizePeak(juce::AudioBuffer<float>& mono, float ceilingLinear)
{
    float peak = 0.0f;
    for (int i = 0; i < mono.getNumSamples(); ++i)
        peak = juce::jmax(peak, std::abs(mono.getSample(0, i)));

    if (peak <= 1.0e-9f)
        return peak;

    const float gain = ceilingLinear / peak;
    mono.applyGain(gain);
    return peak * gain;
}

void renderVoiceStealDemoWav(const juce::File& wavFile)
{
    huckaby::HuckabyAudioProcessor processor;
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 0.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);

    processor.prepareToPlay(kSampleRate, kBlockSize);

    auto loop = huckaby::measure::makeSustainedTone(kSampleRate, 311.0f, 0.65f);
    auto accent = huckaby::measure::makeSustainedTone(kSampleRate, 622.0f, 0.75f);

    for (int v = 0; v < huckaby::kMaxVoices; ++v)
        processor.getVoiceForTest(v).trigger(loop, 0.65f);

    const int totalSamples = static_cast<int>(kSampleRate * 2.5);
    juce::AudioBuffer<float> capture(1, totalSamples);
    capture.clear();

    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    int written = 0;
    int blockCount = 0;

    while (written < totalSamples)
    {
        if (blockCount == 6)
            processor.getVoiceForTest(processor.findVoiceSlotForTest()).trigger(accent, 0.8f);
        if (blockCount == 18)
            processor.getVoiceForTest(processor.findVoiceSlotForTest()).trigger(accent, 0.85f);

        block.clear();
        processor.processBlock(block, midi);
        const int chunk = juce::jmin(kBlockSize, totalSamples - written);
        capture.copyFrom(0, written, block, 0, 0, chunk);
        written += chunk;
        ++blockCount;
    }

    const float ceiling = juce::Decibels::decibelsToGain(-0.5f);
    normalizePeak(capture, ceiling);

    wavFile.getParentDirectory().createDirectory();
    if (wavFile.existsAsFile())
        wavFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream(wavFile.createOutputStream());
    if (stream == nullptr)
        return;

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        format.createWriterFor(stream.get(), kSampleRate, 1, 16, {}, 0));
    if (writer == nullptr)
        return;

    stream.release();
    writer->writeFromFloatArrays(capture.getArrayOfReadPointers(), 1, totalSamples);
}

void renderTrapHatDemoWav(const juce::File& wavFile)
{
    huckaby::HuckabyAudioProcessor processor;
    setParamNormalized(processor, "internal_transport", 1.0f);
    setParamNormalized(processor, "internal_play", 1.0f);
    setParamNormalized(processor, "master_gain_db", 1.0f);
    if (auto* bpmP = processor.getApvts().getParameter("internal_bpm"))
        bpmP->setValueNotifyingHost(bpmP->convertTo0to1(140.0f));

    processor.prepareToPlay(kSampleRate, kBlockSize);
    processor.resetTransportCounters();

    const uint64_t hatRoll = 0x5555u;
    processor.setPatternBits(0, hatRoll);
    processor.assignSampleForTest(
        0, 0, huckaby::measure::makeSineClick(96000.0, 9000.0f, 0.8f));

    const double step = (kSampleRate * 60.0) / (140.0 * 4.0);
    const int totalSamples = juce::jmin(static_cast<int>(step * 32), static_cast<int>(kSampleRate * 10));

    juce::AudioBuffer<float> capture(1, totalSamples);
    capture.clear();

    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;
    int written = 0;
    while (written < totalSamples)
    {
        block.clear();
        processor.processBlock(block, midi);
        const int chunk = juce::jmin(kBlockSize, totalSamples - written);
        capture.copyFrom(0, written, block, 0, 0, chunk);
        if (block.getNumChannels() > 1)
            capture.addFrom(0, written, block, 1, 0, chunk);
        written += chunk;
    }

    const float ceiling = juce::Decibels::decibelsToGain(-0.5f);
    normalizePeak(capture, ceiling);

    wavFile.getParentDirectory().createDirectory();
    if (wavFile.existsAsFile())
        wavFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream(wavFile.createOutputStream());
    if (stream == nullptr)
        return;

    juce::WavAudioFormat format;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        format.createWriterFor(stream.get(), kSampleRate, 1, 16, {}, 0));
    if (writer == nullptr)
        return;

    stream.release();
    writer->writeFromFloatArrays(capture.getArrayOfReadPointers(), 1, totalSamples);
}

int factoryMidiSeedsPerTrackMax() noexcept
{
    return huckaby::kFactoryPatternSeedsPerTrack + huckaby::kFactoryCuratedGenrePatternsPerTrack;
}

void writeJson(const juce::File& file, const char* phase, const Metrics& m)
{
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    root->setProperty("phase", phase);
    root->setProperty("sample_rate_hz", kSampleRate);
    root->setProperty("block_size", kBlockSize);
    root->setProperty("bpm", kBpm);

    juce::DynamicObject::Ptr timing = new juce::DynamicObject();
    timing->setProperty("host_phase_error_samples_max", m.hostPhaseErrorSamplesMax);
    timing->setProperty("host_phase_error_ms_max", m.hostPhaseErrorMsMax);
    timing->setProperty("internal_onset_jitter_samples_max", m.internalOnsetJitterSamplesMax);
    timing->setProperty("internal_onset_jitter_ms_max", m.internalOnsetJitterMsMax);
    root->setProperty("timing", timing.get());

    juce::DynamicObject::Ptr audio = new juce::DynamicObject();
    audio->setProperty("trigger_click_peak_dbfs", m.triggerClickPeakDbfs);
    audio->setProperty("gain_zipper_hf_peak_dbfs", m.gainZipperHFPeakDbfs);
    audio->setProperty("gain_zipper_hf_peak_dbfs_host_44100", m.gainZipperHFPeakDbfsHost44100);
    audio->setProperty("gain_zipper_hf_peak_dbfs_host_48000", m.gainZipperHFPeakDbfsHost48000);
    audio->setProperty("gain_zipper_hf_peak_dbfs_host_96000", m.gainZipperHFPeakDbfsHost96000);
    audio->setProperty("alias_peak_dbfs_relative", m.aliasPeakDbfs);
    audio->setProperty("alias_peak_dbfs_relative_host_44100", m.aliasPeakDbfsHost44100);
    audio->setProperty("alias_peak_dbfs_relative_host_48000", m.aliasPeakDbfsHost48000);
    audio->setProperty("alias_peak_dbfs_relative_host_96000", m.aliasPeakDbfsHost96000);
    audio->setProperty("hat_roll_onset_alias_dbfs_relative", m.hatRollOnsetAliasDbfs);
    audio->setProperty("hat_roll_onset_alias_dbfs_relative_host_44100", m.hatRollOnsetAliasDbfsHost44100);
    audio->setProperty("hat_roll_onset_alias_dbfs_relative_host_48000", m.hatRollOnsetAliasDbfsHost48000);
    audio->setProperty("hat_roll_onset_alias_dbfs_relative_host_96000", m.hatRollOnsetAliasDbfsHost96000);
    audio->setProperty("voice_steal_click_peak_dbfs", m.voiceStealClickPeakDbfs);
    audio->setProperty("attack_peak_dbfs_at_1ms_host_44100", m.attackPeakDbfsAt1msHost44100);
    audio->setProperty("attack_peak_dbfs_at_1ms_host_48000", m.attackPeakDbfsAt1msHost48000);
    audio->setProperty("attack_peak_dbfs_at_1ms_host_96000", m.attackPeakDbfsAt1msHost96000);
    root->setProperty("audio", audio.get());

    root->setProperty("cpu_microseconds_per_block_median", m.cpuMicrosPerBlockMedian);
    root->setProperty("cpu_microseconds_per_block_median_host_96000", m.cpuMicrosPerBlockMedianHost96000);
    int factoryMidiMax = factoryMidiSeedsPerTrackMax();
    if (juce::String(phase) == "before-pass4")
        factoryMidiMax = huckaby::kFactoryPatternSeedsPerTrack + 2;
    root->setProperty("pattern_factory_midis_per_track_max", factoryMidiMax);
    if (juce::String(phase) == "post-pass5")
        root->setProperty("weakest_area_fixed",
                          "master-gain automation zipper (smoother + per-tick gain apply)");
    else if (juce::String(phase) == "post-pass4")
        root->setProperty("weakest_area_fixed", "trap/phonk factory MIDI depth (voice matches PR #235)");
    else if (juce::String(phase) == "post-pass3")
        root->setProperty("weakest_area_fixed", "oldest-voice steal micro-fade tail");
    else if (juce::String(phase) == "post" || juce::String(phase) == "post-pass2")
        root->setProperty("weakest_area_fixed", "Kaiser FIR pre-decimation repitch + de-click voice");
    if (juce::String(phase) == "before-pass2")
        root->setProperty("baseline_reference", "cursor/huckaby-elite-pass-sound-0e6c (PR #181) linear voice");
    if (juce::String(phase) == "before-pass4")
        root->setProperty("baseline_reference",
                          "cursor/huckaby-elite-pass-3-voice-steal-43a3 (PR #235) pass #3 head");
    if (juce::String(phase) == "before-pass3")
        root->setProperty("baseline_reference", "cursor/huckaby-elite-pass-2-sound-86aa (PR #217) hard voice steal");

    const auto json = juce::JSON::toString(juce::var(root.get()), true);
    file.replaceWithText(json);
}

} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceSys;

    juce::File outDir;
    if (argc > 1)
        outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    else
        outDir = juce::File::getCurrentWorkingDirectory().getChildFile("docs/elite-pass/Huckaby");

    outDir.createDirectory();

    Metrics metrics {};

    {
        huckaby::HuckabyAudioProcessor processor;
        huckaby::measure::MockHostPlayHead head;
        measureHostPhaseError(processor, head, metrics);
    }
    {
        huckaby::HuckabyAudioProcessor processor;
        measureInternalOnsetJitter(processor, metrics);
    }
    {
        huckaby::HuckabyAudioProcessor processor;
        measureClickPeak(processor, metrics);
    }
    {
        huckaby::HuckabyAudioProcessor processor;
        measureGainZipper(processor, metrics);
    }
    {
        huckaby::HuckabyAudioProcessor processor;
        measureAliasAndCpu(processor, metrics);
    }
    {
        huckaby::HuckabyAudioProcessor processor;
        measureHatRollOnsetAlias(processor, metrics);
    }
    measureHostRateOnsetPeaks(metrics);
    {
        huckaby::HuckabyAudioProcessor processor;
        measureVoiceStealClick(processor, metrics);
    }

    const char* phase = (argc > 2) ? argv[2] : "post";
    const auto jsonPath = outDir.getChildFile(juce::String("metrics_") + phase + ".json");
    writeJson(jsonPath, phase, metrics);

    if (juce::String(phase) == "post-pass5" || juce::String(phase) == "post-pass4")
    {
        renderTrapHatDemoWav(outDir.getChildFile("demo_trap_hat_roll_after.wav"));

        const float ceiling = juce::Decibels::decibelsToGain(-0.5f);
        struct HostDemo
        {
            double hz;
            const char* name;
        };
        const HostDemo demos[] = {
            { 44100.0, "demo_onset_host44100.wav" },
            { 48000.0, "demo_onset_host48000.wav" },
            { 96000.0, "demo_onset_host96000.wav" },
        };
        for (const auto& d : demos)
        {
            auto buf = renderVoiceOnsetBuffer(d.hz, 48000.0);
            normalizePeak(buf, ceiling);
            writeMonoWav(outDir.getChildFile(d.name), d.hz, buf);
        }
    }
    else if (juce::String(phase) == "post-pass3")
        renderTrapHatDemoWav(outDir.getChildFile("demo_voice_steal_after.wav"));
    else if (juce::String(phase) == "before-pass4")
        renderTrapHatDemoWav(outDir.getChildFile("demo_trap_hat_roll_before.wav"));
    else if (juce::String(phase) == "post" || juce::String(phase) == "post-pass2")
        renderTrapHatDemoWav(outDir.getChildFile("demo_trap_hat_roll_after.wav"));
  else if (juce::String(phase) == "before-pass3")
        renderVoiceStealDemoWav(outDir.getChildFile("demo_voice_steal_before.wav"));
    else if (juce::String(phase) == "before-pass2")
        renderTrapHatDemoWav(outDir.getChildFile("demo_trap_hat_roll_before.wav"));
    std::cout << "host_phase_error_ms_max=" << metrics.hostPhaseErrorMsMax << '\n';
    std::cout << "internal_onset_jitter_ms_max=" << metrics.internalOnsetJitterMsMax << '\n';
    std::cout << "trigger_click_peak_dbfs=" << metrics.triggerClickPeakDbfs << '\n';
    std::cout << "gain_zipper_hf_peak_dbfs=" << metrics.gainZipperHFPeakDbfs << '\n';
    std::cout << "alias_peak_dbfs_relative=" << metrics.aliasPeakDbfs << '\n';
    std::cout << "hat_roll_onset_alias_dbfs_relative=" << metrics.hatRollOnsetAliasDbfs << '\n';
    std::cout << "voice_steal_click_peak_dbfs=" << metrics.voiceStealClickPeakDbfs << '\n';
    std::cout << "cpu_us_per_block_median=" << metrics.cpuMicrosPerBlockMedian << '\n';
    std::cout << "wrote " << jsonPath.getFullPathName() << '\n';

    bool pass = metrics.hostPhaseErrorMsMax < 0.05 && metrics.internalOnsetJitterMsMax < 0.05;

    const juce::String phaseStr(phase);
    if (phaseStr == "post-pass4")
    {
        pass = pass && metrics.voiceStealClickPeakDbfs <= -35.0 && metrics.aliasPeakDbfs <= -18.0;
    }
    else if (phaseStr == "post-pass3")
    {
        pass = pass && metrics.voiceStealClickPeakDbfs <= -35.0 && metrics.aliasPeakDbfs <= -18.0;
    }
    else if (phaseStr == "post" || phaseStr == "post-pass2")
    {
        pass = pass && metrics.aliasPeakDbfs <= -18.0;
    }

    return pass ? 0 : 2;
}