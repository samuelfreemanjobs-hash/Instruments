// Offline progression voicing metrics (elite pass #5).
#include "../../DPF-MIDI/MusicTheory/MusicTheory.h"
#include "../../Products/ChordEngine/Source/ProgressionLibrary.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace
{

constexpr float kDefaultSpread = 0.35f;
constexpr int kBaseMidi = 52;

int stepVoiceLeadingMaxLeap(const std::vector<int>& prev, const std::vector<int>& next)
{
    if (prev.empty() || next.empty())
        return 0;

    std::vector<int> a = prev;
    std::vector<int> b = next;
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());

    const size_t pairs = std::min(a.size(), b.size());
    int maxLeap = 0;
    for (size_t i = 0; i < pairs; ++i)
        maxLeap = std::max(maxLeap, std::abs(b[i] - a[i]));

    if (a.size() > b.size())
    {
        for (size_t i = pairs; i < a.size(); ++i)
        {
            int nearest = 127;
            for (size_t j = 0; j < b.size(); ++j)
                nearest = std::min(nearest, std::abs(a[i] - b[j]));
            maxLeap = std::max(maxLeap, nearest);
        }
    }
    else if (b.size() > a.size())
    {
        for (size_t i = pairs; i < b.size(); ++i)
        {
            int nearest = 127;
            for (size_t j = 0; j < a.size(); ++j)
                nearest = std::min(nearest, std::abs(b[i] - a[j]));
            maxLeap = std::max(maxLeap, nearest);
        }
    }
    return maxLeap;
}

int progressionMaxLeap(const disklordz::chordengine::StarterProgression& preset)
{
    std::vector<int> prev;
    int maxLeap = 0;
    for (int step = 0; step < 4; ++step)
    {
        const auto& slot = preset.slots[static_cast<size_t>(step)];
        const std::vector<int>* prevPtr = prev.empty() ? nullptr : &prev;
        const auto notes = disklordz::theory::buildProgressionVoicing(
            preset.defaultRootPc,
            preset.recommendedScale,
            slot.degree1Based,
            slot.quality,
            0,
            kDefaultSpread,
            kBaseMidi,
            prevPtr);

        if (!prev.empty())
            maxLeap = std::max(maxLeap, stepVoiceLeadingMaxLeap(prev, notes));
        prev = notes;
    }
    return maxLeap;
}

int progressionMaxMidi(const disklordz::chordengine::StarterProgression& preset)
{
    int maxNote = 0;
    std::vector<int> prev;
    for (int step = 0; step < 4; ++step)
    {
        const auto& slot = preset.slots[static_cast<size_t>(step)];
        const std::vector<int>* prevPtr = prev.empty() ? nullptr : &prev;
        const auto notes = disklordz::theory::buildProgressionVoicing(
            preset.defaultRootPc,
            preset.recommendedScale,
            slot.degree1Based,
            slot.quality,
            0,
            kDefaultSpread,
            kBaseMidi,
            prevPtr);
        for (int n : notes)
            maxNote = std::max(maxNote, n);
        prev = notes;
    }
    return maxNote;
}

int countMuddySteps(const disklordz::chordengine::StarterProgression& preset)
{
    std::vector<int> prev;
    int muddy = 0;
    for (int step = 0; step < 4; ++step)
    {
        const auto& slot = preset.slots[static_cast<size_t>(step)];
        const std::vector<int>* prevPtr = prev.empty() ? nullptr : &prev;
        auto notes = disklordz::theory::buildProgressionVoicing(
            preset.defaultRootPc,
            preset.recommendedScale,
            slot.degree1Based,
            slot.quality,
            0,
            kDefaultSpread,
            kBaseMidi,
            prevPtr);
        std::vector<int> low;
        for (int n : notes)
            if (n < 54)
                low.push_back(n);
        if (low.size() >= 3)
        {
            std::sort(low.begin(), low.end());
            if (low.back() - low.front() <= 4)
                ++muddy;
        }
        prev = notes;
    }
    return muddy;
}

struct BankStats
{
    int max_leap_semitones = 0;
    int max_midi_note = 0;
    int muddy_low_steps = 0;
};

BankStats measureProgressionBank()
{
    BankStats s{};
    for (const auto& preset : disklordz::chordengine::starterProgressions())
    {
        s.max_leap_semitones =
            std::max(s.max_leap_semitones, progressionMaxLeap(preset));
        s.max_midi_note = std::max(s.max_midi_note, progressionMaxMidi(preset));
        s.muddy_low_steps += countMuddySteps(preset);
    }
    return s;
}

BankStats measureLegacyIndependentBank()
{
    BankStats s{};
    for (const auto& preset : disklordz::chordengine::starterProgressions())
    {
        std::vector<int> prev;
        for (int step = 0; step < 4; ++step)
        {
            const auto& slot = preset.slots[static_cast<size_t>(step)];
            const auto notes = disklordz::theory::buildVoicedChord(
                preset.defaultRootPc,
                preset.recommendedScale,
                slot.degree1Based,
                slot.quality,
                0,
                kDefaultSpread,
                kBaseMidi);
            if (!prev.empty())
                s.max_leap_semitones =
                    std::max(s.max_leap_semitones, stepVoiceLeadingMaxLeap(prev, notes));
            for (int nn : notes)
                s.max_midi_note = std::max(s.max_midi_note, nn);
            prev = notes;
        }
    }
    return s;
}

} // namespace

int main()
{
    const auto independent = measureLegacyIndependentBank();
    BankStats led{};
    for (const auto& preset : disklordz::chordengine::starterProgressions())
    {
        const int leap = progressionMaxLeap(preset);
        led.max_leap_semitones = std::max(led.max_leap_semitones, leap);
        led.max_midi_note = std::max(led.max_midi_note, progressionMaxMidi(preset));
        led.muddy_low_steps += countMuddySteps(preset);
        (void)leap;
    }

    std::printf("progression_max_leap_semitones=%d\n", led.max_leap_semitones);
    std::printf("progression_max_midi_note=%d\n", led.max_midi_note);
    std::printf("progression_muddy_low_steps=%d\n", led.muddy_low_steps);
    std::printf("independent_max_leap_semitones=%d\n", independent.max_leap_semitones);
    std::printf("independent_max_midi_note=%d\n", independent.max_midi_note);
    return 0;
}