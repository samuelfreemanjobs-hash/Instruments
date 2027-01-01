// Offline metrics: spread/voicing parameter retarget + split-block click probe.
#include "../../DPF-MIDI/MusicTheory/MusicTheory.h"
#include "../../Products/ChordEngine/Source/PluginProcessor.h"
#include "../../Products/ChordEngine/Source/ProgressionLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <vector>

namespace
{
constexpr int kBlockFull = 512;
constexpr int kSplitA = 64;

int choiceIndex(const juce::AudioProcessorValueTreeState& apvts, const char* id)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(id)))
        return choice->getIndex();
    return 0;
}

void setBoolParam(ChordEngineAudioProcessor& p, const char* id, bool on)
{
    if (auto* raw = p.getApvts().getRawParameterValue(id))
        raw->store(on ? 1.0f : 0.0f);
}

void setFloatParam(ChordEngineAudioProcessor& p, const char* id, float v01)
{
    if (auto* param = p.getApvts().getParameter(id))
        param->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, v01));
}

std::vector<int> expectedVoicingForStep(ChordEngineAudioProcessor& p,
                                         int step,
                                         int inversion,
                                         float spread)
{
    if (step < 0)
        return {};
    const auto& apvts = p.getApvts();
    const int presetIdx = choiceIndex(apvts, "preset");
    const auto& preset = disklordz::chordengine::starterProgressions()
        [static_cast<size_t>(presetIdx)];
    const auto& slot = preset.slots[static_cast<size_t>(step)];
    const int rootPc = choiceIndex(apvts, "root");
    const auto scale =
        static_cast<disklordz::theory::ScaleType>(choiceIndex(apvts, "scale"));
    return disklordz::theory::buildProgressionVoicing(
        rootPc, scale, slot.degree1Based, slot.quality, inversion, spread, 52, nullptr);
}

struct MidiTrace
{
    std::set<int> held;

    void ingest(const juce::MidiBuffer& buffer)
    {
        for (const auto metadata : buffer)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn())
                held.insert(msg.getNoteNumber());
            else if (msg.isNoteOff())
                held.erase(msg.getNoteNumber());
        }
    }
};

int maxHeldPitchMismatch(const std::set<int>& held, const std::vector<int>& expected)
{
    if (expected.empty())
        return 0;
    std::vector<int> sorted(held.begin(), held.end());
    std::sort(sorted.begin(), sorted.end());
    if (sorted.size() != expected.size())
        return 12;
    int worst = 0;
    for (size_t i = 0; i < expected.size(); ++i)
        worst = std::max(worst, std::abs(sorted[i] - expected[i]));
    return worst;
}

void establishAuditionHold(ChordEngineAudioProcessor& p, MidiTrace& trace, bool hostMidi)
{
    setBoolParam(p, "audition", true);
    setBoolParam(p, "sendHostMidi", hostMidi);
    setFloatParam(p, "spread", 0.35f);
    p.triggerAudition();
    juce::AudioBuffer<float> buffer(2, kBlockFull);
    for (int i = 0; i < 24; ++i)
    {
        juce::MidiBuffer midi;
        p.processBlock(buffer, midi);
        trace.ingest(midi);
    }
}

int measureVoicingParamLagSemitones(ChordEngineAudioProcessor& p)
{
    MidiTrace trace;
    establishAuditionHold(p, trace, true);
    const int step = p.getPlayheadStep();

    const int invBefore = 0;
    const int invAfter = 2;
    const int baselineLag =
        maxHeldPitchMismatch(trace.held, expectedVoicingForStep(p, step, invBefore, 0.35f));
    if (baselineLag > 0)
        return baselineLag;

    if (auto* inv = p.getApvts().getParameter("inversion"))
        inv->setValueNotifyingHost(static_cast<float>(invAfter) / 3.0f);

    juce::AudioBuffer<float> buffer(2, kBlockFull);
    juce::MidiBuffer midi;
    p.processBlock(buffer, midi);
    trace.ingest(midi);
    return maxHeldPitchMismatch(trace.held, expectedVoicingForStep(p, step, invAfter, 0.35f));
}

float measureSplitBlockSpreadRetargetClick(ChordEngineAudioProcessor& p)
{
    MidiTrace trace;
    establishAuditionHold(p, trace, false);
    juce::AudioBuffer<float> buffer(2, kBlockFull);
    juce::MidiBuffer midi;
    p.processBlock(buffer, midi);
    const float prevTail = buffer.getSample(0, buffer.getNumSamples() - 1);

    if (auto* inv = p.getApvts().getParameter("inversion"))
        inv->setValueNotifyingHost(2.0f / 3.0f);
    buffer.setSize(2, kSplitA, false, false, true);
    p.processBlock(buffer, midi);
    float peakBoundary = std::abs(buffer.getSample(0, 0) - prevTail);

    buffer.setSize(2, kBlockFull - kSplitA, false, false, true);
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.01f), kSplitA);
    midi.addEvent(juce::MidiMessage::noteOff(1, 60), 300);
    p.processBlock(buffer, midi);

    if (peakBoundary <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peakBoundary)));
}

void writeMonoWav16(const char* path, const std::vector<float>& mono, double sampleRate)
{
    std::ofstream out(path, std::ios::binary);
    const uint32_t dataBytes = static_cast<uint32_t>(mono.size() * 2u);
    const uint32_t riffSize = 36u + dataBytes;
    const uint16_t audioFormat = 1;
    const uint16_t numChannels = 1;
    const uint32_t byteRate = static_cast<uint32_t>(sampleRate * 2.0);
    const uint16_t blockAlign = 2;
    const uint16_t bitsPerSample = 16;

    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riffSize), 4);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    const uint32_t fmtSize = 16;
    out.write(reinterpret_cast<const char*>(&fmtSize), 4);
    out.write(reinterpret_cast<const char*>(&audioFormat), 2);
    out.write(reinterpret_cast<const char*>(&numChannels), 2);
    const uint32_t sr32 = static_cast<uint32_t>(sampleRate);
    out.write(reinterpret_cast<const char*>(&sr32), 4);
    out.write(reinterpret_cast<const char*>(&byteRate), 4);
    out.write(reinterpret_cast<const char*>(&blockAlign), 2);
    out.write(reinterpret_cast<const char*>(&bitsPerSample), 2);
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&dataBytes), 4);
    for (float s : mono)
    {
        const short v = static_cast<short>(juce::jlimit(-1.0f, 1.0f, s) * 32767.0f);
        out.write(reinterpret_cast<const char*>(&v), 2);
    }
}

void attenuateToCeiling(std::vector<float>& mono, float ceilingDbfs)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max(peak, std::abs(s));
    const float target = std::pow(10.0f, ceilingDbfs / 20.0f);
    if (peak > target && peak > 1.0e-12f)
    {
        const float g = target / peak;
        for (float& s : mono)
            s *= g;
    }
}

void exportInversionRetargetDemo(double sampleRate)
{
    ChordEngineAudioProcessor p;
    p.prepareToPlay(sampleRate, kBlockFull);
    p.reset();
    MidiTrace trace;
    establishAuditionHold(p, trace, false);

    std::vector<float> mono;
    auto captureBlocks = [&](int n) {
        juce::AudioBuffer<float> buffer(2, kBlockFull);
        for (int i = 0; i < n; ++i)
        {
            juce::MidiBuffer midi;
            p.processBlock(buffer, midi);
            for (int s = 0; s < buffer.getNumSamples(); ++s)
                mono.push_back(buffer.getSample(0, s));
        }
    };

    captureBlocks(18);
    if (auto* inv = p.getApvts().getParameter("inversion"))
        inv->setValueNotifyingHost(2.0f / 3.0f);
    captureBlocks(28);
    attenuateToCeiling(mono, -0.5f);
    writeMonoWav16("demo_inversion_retarget.wav", mono, sampleRate);
}

void printAll(double sampleRate)
{
    ChordEngineAudioProcessor processor;
    processor.prepareToPlay(sampleRate, kBlockFull);
    processor.reset();
    const int lag = measureVoicingParamLagSemitones(processor);

    processor.prepareToPlay(sampleRate, kBlockFull);
    processor.reset();
    const float click = measureSplitBlockSpreadRetargetClick(processor);

    std::printf("sample_rate=%.0f buffer=%d\n", sampleRate, kBlockFull);
    std::printf("voicing_param_lag_semitones=%d\n", lag);
    std::printf("spread_retarget_block_split_click_dbfs=%.3f\n", click);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc >= 2 && std::strcmp(argv[1], "export-wavs") == 0)
    {
        double rate = 48000.0;
        if (argc >= 3)
            rate = std::atof(argv[2]);
        exportInversionRetargetDemo(rate);
        std::printf("wrote demo_inversion_retarget.wav\n");
        return 0;
    }

    if (argc >= 2 && std::strcmp(argv[1], "all-multi") == 0)
    {
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            printAll(rate);
            std::printf("---\n");
        }
        return 0;
    }

    double rate = 48000.0;
    if (argc >= 2)
        rate = std::atof(argv[1]);
    printAll(rate);
    return 0;
}