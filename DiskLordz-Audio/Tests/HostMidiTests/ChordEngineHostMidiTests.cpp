// Regression tests for CHORD ENGINE host MIDI voicing (separate from preview legato).
#include "../../DPF-MIDI/MusicTheory/MusicTheory.h"
#include "../../Products/ChordEngine/Source/ProgressionLibrary.h"
#include "../../Products/ChordEngine/Source/PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <set>
#include <vector>

namespace
{
constexpr int kBlockSize = 512;
constexpr double kSampleRate = 48000.0;
constexpr double kBpm = 140.0;

int choiceIndex(const juce::AudioProcessorValueTreeState& apvts, const char* id)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(apvts.getParameter(id)))
        return choice->getIndex();
    return 0;
}

std::vector<int> chordNotesForPresetStep(ChordEngineAudioProcessor& processor,
                                          int presetIndex,
                                          int stepIndex)
{
    const auto& preset = disklordz::chordengine::starterProgressions()
        [static_cast<size_t>(presetIndex)];
    const auto& slot = preset.slots[static_cast<size_t>(stepIndex)];
    const auto& apvts = processor.getApvts();
    const int inversion =
        static_cast<int>(processor.getApvts().getRawParameterValue("inversion")->load());
    const float spread = apvts.getRawParameterValue("spread")->load();
    const int rootPc = choiceIndex(apvts, "root");
    const auto scale =
        static_cast<disklordz::theory::ScaleType>(choiceIndex(apvts, "scale"));
    const std::vector<int>* prevPtr = nullptr;
    std::vector<int> prevStorage;
    if (stepIndex > 0)
    {
        prevStorage = chordNotesForPresetStep(processor, presetIndex, stepIndex - 1);
        if (!prevStorage.empty())
            prevPtr = &prevStorage;
    }
    return disklordz::theory::buildProgressionVoicing(
        rootPc, scale, slot.degree1Based, slot.quality, inversion, spread, 52, prevPtr);
}

struct MidiTrace
{
    std::vector<juce::MidiMessage> events;
    std::set<int> hostHeld;

    void ingest(const juce::MidiBuffer& buffer)
    {
        for (const auto metadata : buffer)
        {
            const auto msg = metadata.getMessage();
            events.push_back(msg);
            if (msg.isNoteOn())
                hostHeld.insert(msg.getNoteNumber());
            else if (msg.isNoteOff())
                hostHeld.erase(msg.getNoteNumber());
        }
    }

    void clear() { events.clear(); }

    int countNoteOn(int note) const
    {
        int n = 0;
        for (const auto& m : events)
            if (m.isNoteOn() && m.getNoteNumber() == note)
                ++n;
        return n;
    }

    int countNoteOff(int note) const
    {
        int n = 0;
        for (const auto& m : events)
            if (m.isNoteOff() && m.getNoteNumber() == note)
                ++n;
        return n;
    }
};

int blocksPerChordStep()
{
    const double ppqPerBlock =
        static_cast<double>(kBlockSize) * (kBpm / 60.0) / kSampleRate;
    const double quartersPerChord = 4.0;
    return static_cast<int>(std::ceil(quartersPerChord / ppqPerBlock)) + 1;
}

void setBoolParam(ChordEngineAudioProcessor& processor, const char* id, bool value)
{
    if (auto* raw = processor.getApvts().getRawParameterValue(id))
        raw->store(value ? 1.0f : 0.0f);
}

void runBlocks(ChordEngineAudioProcessor& processor, int numBlocks, MidiTrace& trace)
{
    juce::AudioBuffer<float> buffer(2, kBlockSize);
    for (int i = 0; i < numBlocks; ++i)
    {
        juce::MidiBuffer midi;
        buffer.clear();
        processor.processBlock(buffer, midi);
        trace.ingest(midi);
    }
}

bool setsEqual(const std::set<int>& a, const std::vector<int>& b)
{
    if (a.size() != b.size())
        return false;
    for (int n : b)
        if (a.find(n) == a.end())
            return false;
    return true;
}

#define EXPECT_TRUE(cond, msg)                                                                       \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            std::cerr << "FAIL: " << msg << '\n';                                                  \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

void test_legato_shared_while_host_midi_continuously_on()
{
    ChordEngineAudioProcessor processor;
    processor.prepareToPlay(kSampleRate, kBlockSize);

    setBoolParam(processor, "sendHostMidi", true);
    setBoolParam(processor, "audition", true);
    processor.triggerAudition();

    processor.setCurrentProgram(0);
    const auto step0 = chordNotesForPresetStep(processor, 0, 0);
    const auto step1 = chordNotesForPresetStep(processor, 0, 1);

    MidiTrace trace;
    {
        juce::AudioBuffer<float> buffer(2, kBlockSize);
        juce::MidiBuffer midi;
        processor.processBlock(buffer, midi);
        trace.ingest(midi);
    }
    EXPECT_TRUE(setsEqual(trace.hostHeld, step0),
                "first audition block should establish full host step0 chord");
    EXPECT_TRUE(processor.getPlayheadStep() == 0, "still on progression step 0");

    trace.clear();
    runBlocks(processor, blocksPerChordStep(), trace);

    std::set<int> shared;
    for (int n : step0)
        if (std::find(step1.begin(), step1.end(), n) != step1.end())
            shared.insert(n);

    for (int n : shared)
        EXPECT_TRUE(trace.countNoteOn(n) == 0, "shared tone must not retrigger on host legato step");

    for (int n : step1)
    {
        if (shared.find(n) != shared.end())
            continue;
        EXPECT_TRUE(trace.countNoteOn(n) == 1, "new step1 tone needs host Note On");
    }

    for (int n : step0)
    {
        if (std::find(step1.begin(), step1.end(), n) != step1.end())
            continue;
        EXPECT_TRUE(trace.countNoteOff(n) == 1, "departed step0 tone needs host Note Off");
    }

    EXPECT_TRUE(setsEqual(trace.hostHeld, step1), "host bus should match step1 after transition");
}

void test_toggle_on_mid_progression_catch_up()
{
    ChordEngineAudioProcessor processor;
    processor.prepareToPlay(kSampleRate, kBlockSize);

    setBoolParam(processor, "sendHostMidi", false);
    setBoolParam(processor, "audition", true);
    processor.triggerAudition();

    processor.setCurrentProgram(0);
    const auto step0 = chordNotesForPresetStep(processor, 0, 0);
    const auto step1 = chordNotesForPresetStep(processor, 0, 1);

    MidiTrace trace;
    runBlocks(processor, blocksPerChordStep() / 2, trace);
    EXPECT_TRUE(trace.hostHeld.empty(), "host MIDI off: no outbound notes yet");

    setBoolParam(processor, "sendHostMidi", true);
    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer catchUpMidi;
    processor.processBlock(buffer, catchUpMidi);
    trace.ingest(catchUpMidi);

    EXPECT_TRUE(setsEqual(trace.hostHeld, step0),
                "toggle ON should catch up current audition chord to host");

    trace.clear();
    runBlocks(processor, blocksPerChordStep(), trace);

    for (int n : step1)
        EXPECT_TRUE(trace.countNoteOn(n) >= (std::find(step0.begin(), step0.end(), n) == step0.end()
                                                 ? 1
                                                 : 0),
                    "step with shared tones sends missing host Note Ons after catch-up");
    EXPECT_TRUE(setsEqual(trace.hostHeld, step1), "host bus after shared-tone step");
}

void test_repeated_chord_after_toggle_on()
{
    ChordEngineAudioProcessor processor;
    processor.prepareToPlay(kSampleRate, kBlockSize);

    setBoolParam(processor, "sendHostMidi", false);
    setBoolParam(processor, "audition", true);
    processor.triggerAudition();

    const int stepBlocks = blocksPerChordStep();
    processor.setCurrentProgram(0);
    const auto step0 = chordNotesForPresetStep(processor, 0, 0);

    MidiTrace warmup;
    runBlocks(processor, stepBlocks / 2, warmup);

    setBoolParam(processor, "sendHostMidi", true);
    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer midi;
    processor.processBlock(buffer, midi);

    MidiTrace trace;
    trace.ingest(midi); // catch-up Note Ons from toggle ON
    runBlocks(processor, stepBlocks * 4, trace);

    const auto step3 = chordNotesForPresetStep(processor, 0, 3);
    const auto& preset = disklordz::chordengine::starterProgressions()[0];
    const auto step0AfterWrap = disklordz::theory::buildProgressionVoicing(
        choiceIndex(processor.getApvts(), "root"),
        static_cast<disklordz::theory::ScaleType>(choiceIndex(processor.getApvts(), "scale")),
        preset.slots[0].degree1Based, preset.slots[0].quality,
        static_cast<int>(processor.getApvts().getRawParameterValue("inversion")->load()),
        processor.getApvts().getRawParameterValue("spread")->load(), 52, &step3);

    for (int n : step0AfterWrap)
        EXPECT_TRUE(trace.countNoteOn(n) >= 1, "repeated progression step must re-assert host Note Ons");
    EXPECT_TRUE(setsEqual(trace.hostHeld, step0AfterWrap), "host held after loop matches voiced step 0");
}

void test_toggle_off_flushes_host_notes()
{
    ChordEngineAudioProcessor processor;
    processor.prepareToPlay(kSampleRate, kBlockSize);

    setBoolParam(processor, "sendHostMidi", true);
    setBoolParam(processor, "audition", true);
    processor.triggerAudition();

    MidiTrace trace;
    runBlocks(processor, blocksPerChordStep(), trace);
    EXPECT_TRUE(!trace.hostHeld.empty(), "host should be holding notes before toggle off");

    setBoolParam(processor, "sendHostMidi", false);
    juce::AudioBuffer<float> buffer(2, kBlockSize);
    juce::MidiBuffer flushMidi;
    processor.processBlock(buffer, flushMidi);

    int noteOffs = 0;
    for (const auto metadata : flushMidi)
        if (metadata.getMessage().isNoteOff())
            ++noteOffs;
    EXPECT_TRUE(noteOffs > 0, "toggle OFF must emit host Note Offs");

    trace.hostHeld.clear();
    trace.ingest(flushMidi);
    EXPECT_TRUE(trace.hostHeld.empty(), "host held set empty after flush");

    trace.clear();
    runBlocks(processor, blocksPerChordStep(), trace);
    EXPECT_TRUE(trace.events.empty(), "no host MIDI while send disabled");
}

} // namespace

int main()
{
    test_legato_shared_while_host_midi_continuously_on();
    test_toggle_on_mid_progression_catch_up();
    test_repeated_chord_after_toggle_on();
    test_toggle_off_flushes_host_notes();
    std::cout << "ChordEngineHostMidiTests: OK\n";
    return 0;
}