// Exhaustive voicing contract: chord pitch classes, register ceiling, no duplicate MIDI.
#include "../../DPF-MIDI/MusicTheory/MusicTheory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace
{

using namespace disklordz::theory;

/** Intended chord pitch classes (independent of spread register shifts). */
std::vector<int> intendedChordPitchClasses(int rootPc,
                                           ScaleType scale,
                                           int degree1Based,
                                           ChordQuality quality,
                                           int baseOctaveMidi)
{
    const int chordRootPc = chordRootPitchClass(rootPc, scale, degree1Based);
    const int bassMidi = baseOctaveMidi + chordRootPc;

    static constexpr int kSteps[] = { 0, 4, 7, 11 };
    int offsets[4];
    int count = 3;
    switch (quality)
    {
    case ChordQuality::minor:
        offsets[0] = 0;
        offsets[1] = 3;
        offsets[2] = 7;
        break;
    case ChordQuality::major:
        offsets[0] = 0;
        offsets[1] = 4;
        offsets[2] = 7;
        break;
    case ChordQuality::diminished:
        offsets[0] = 0;
        offsets[1] = 3;
        offsets[2] = 6;
        break;
    case ChordQuality::dominant7:
        offsets[0] = 0;
        offsets[1] = 4;
        offsets[2] = 7;
        offsets[3] = 10;
        count = 4;
        break;
    case ChordQuality::minor7:
        offsets[0] = 0;
        offsets[1] = 3;
        offsets[2] = 7;
        offsets[3] = 10;
        count = 4;
        break;
    case ChordQuality::major7:
        offsets[0] = 0;
        offsets[1] = 4;
        offsets[2] = 7;
        offsets[3] = 11;
        count = 4;
        break;
    case ChordQuality::sus2:
        offsets[0] = 0;
        offsets[1] = 2;
        offsets[2] = 7;
        break;
    case ChordQuality::sus4:
        offsets[0] = 0;
        offsets[1] = 5;
        offsets[2] = 7;
        break;
    default:
        (void)kSteps;
        offsets[0] = 0;
        offsets[1] = 3;
        offsets[2] = 7;
        break;
    }

    std::vector<int> pcs;
    pcs.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
        pcs.push_back((bassMidi + offsets[i]) % 12);
    std::sort(pcs.begin(), pcs.end());
    return pcs;
}

int topCeilingForSpread(float spread01)
{
    spread01 = std::max(0.0f, std::min(1.0f, spread01));
    return 72 + static_cast<int>(std::round(spread01 * 12.0f));
}

bool assertVoicingContract(const std::vector<int>& notes,
                           const std::vector<int>& expectedPcs,
                           int ceilingMidi,
                           const char* label)
{
    if (notes.size() != expectedPcs.size())
    {
        std::fprintf(stderr, "FAIL %s: note count %zu expected %zu\n",
                     label,
                     notes.size(),
                     expectedPcs.size());
        return false;
    }

    std::set<int> seenMidi;
    std::set<int> seenPc;
    for (int n : notes)
    {
        if (n > ceilingMidi)
        {
            std::fprintf(stderr, "FAIL %s: MIDI %d above ceiling %d\n", label, n, ceilingMidi);
            return false;
        }
        const int pc = (n % 12 + 12) % 12;
        if (!std::binary_search(expectedPcs.begin(), expectedPcs.end(), pc))
        {
            std::fprintf(stderr, "FAIL %s: pitch class %d not in chord\n", label, pc);
            return false;
        }
        if (!seenMidi.insert(n).second)
        {
            std::fprintf(stderr, "FAIL %s: duplicate MIDI %d\n", label, n);
            return false;
        }
        if (!seenPc.insert(pc).second)
        {
            std::fprintf(stderr, "FAIL %s: duplicate pitch class %d\n", label, pc);
            return false;
        }
    }
    return true;
}

bool runExhaustiveMatrix()
{
    const ScaleType scales[] = { ScaleType::naturalMinor, ScaleType::major };
    const int roots[] = { 0, 5, 11 };
    const int baseOctaves[] = { 48, 52, 56 };
    const float spreads[] = { 0.0f, 0.35f, 1.0f };
    constexpr int kDegree = 1;

    int cases = 0;
    for (ChordQuality quality = ChordQuality::minor; quality < ChordQuality::count;
         quality = static_cast<ChordQuality>(static_cast<int>(quality) + 1))
    {
        for (ScaleType scale : scales)
        {
            for (int rootPc : roots)
            {
                for (int baseOct : baseOctaves)
                {
                    const auto expectedPcs =
                        intendedChordPitchClasses(rootPc, scale, kDegree, quality, baseOct);
                    const int maxInv = static_cast<int>(expectedPcs.size()) - 1;

                    for (int inv = 0; inv <= maxInv; ++inv)
                    {

                        for (float spread : spreads)
                        {
                            const int ceiling = topCeilingForSpread(spread);
                            ++cases;

                            const auto voiced = buildVoicedChord(
                                rootPc, scale, kDegree, quality, inv, spread, baseOct);
                            char labelBuf[160];
                            std::snprintf(labelBuf,
                                          sizeof(labelBuf),
                                          "buildVoicedChord q=%d inv=%d root=%d base=%d spread=%.2f",
                                          static_cast<int>(quality),
                                          inv,
                                          rootPc,
                                          baseOct,
                                          static_cast<double>(spread));
                            if (!assertVoicingContract(voiced, expectedPcs, ceiling, labelBuf))
                                return false;

                            const auto prog = buildProgressionVoicing(
                                rootPc, scale, kDegree, quality, inv, spread, baseOct, nullptr);
                            std::snprintf(labelBuf,
                                          sizeof(labelBuf),
                                          "buildProgressionVoicing q=%d inv=%d root=%d base=%d spread=%.2f",
                                          static_cast<int>(quality),
                                          inv,
                                          rootPc,
                                          baseOct,
                                          static_cast<double>(spread));
                            if (!assertVoicingContract(prog, expectedPcs, ceiling, labelBuf))
                                return false;
                        }
                    }
                }
            }
        }
    }

    std::printf("ChordEngineVoicingContractTests: OK (%d matrix cases)\n", cases);
    return true;
}

bool regressionHighRootMinor7Inversion3()
{
    const auto notes =
        buildProgressionVoicing(11, ScaleType::naturalMinor, 1, ChordQuality::minor7, 3, 0.0f, 52, nullptr);
    const auto expected =
        intendedChordPitchClasses(11, ScaleType::naturalMinor, 1, ChordQuality::minor7, 52);
    return assertVoicingContract(notes, expected, 72, "review case minor7 inv3 B root");
}

} // namespace

int main()
{
    if (!regressionHighRootMinor7Inversion3())
        return 1;
    if (!runExhaustiveMatrix())
        return 1;
    return 0;
}