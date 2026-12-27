// One-off metrics when MusicTheory lacks buildProgressionVoicing (parent branch).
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
        maxLeap = std::max(maxLeap, std::abs(b[static_cast<int>(i)] - a[static_cast<int>(i)]));
    return maxLeap;
}

} // namespace

int main()
{
    int maxLeap = 0;
    int maxMidi = 0;
    int muddy = 0;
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
                maxLeap = std::max(maxLeap, stepVoiceLeadingMaxLeap(prev, notes));
            for (int n : notes)
                maxMidi = std::max(maxMidi, n);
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
    }
    std::printf("progression_max_leap_semitones=%d\n", maxLeap);
    std::printf("progression_max_midi_note=%d\n", maxMidi);
    std::printf("progression_muddy_low_steps=%d\n", muddy);
    return 0;
}