#include "MusicTheory.h"

#include <algorithm>
#include <cmath>

namespace disklordz::theory
{

namespace
{

std::array<int, 7> scaleIntervals(ScaleType scale)
{
    switch (scale)
    {
    case ScaleType::naturalMinor:
        return { 0, 2, 3, 5, 7, 8, 10 };
    case ScaleType::harmonicMinor:
        return { 0, 2, 3, 5, 7, 8, 11 };
    case ScaleType::major:
        return { 0, 2, 4, 5, 7, 9, 11 };
    case ScaleType::phrygian:
        return { 0, 1, 3, 5, 7, 8, 10 };
    default:
        return { 0, 2, 3, 5, 7, 8, 10 };
    }
}

int degreeToPc(int rootPc, ScaleType scale, int degree1Based)
{
    const auto steps = scaleIntervals(scale);
    const int idx = (degree1Based - 1) % 7;
    return (rootPc + steps[static_cast<size_t>(idx)] + 12) % 12;
}

int spreadAwareTopCeiling(float spread01)
{
    spread01 = std::clamp(spread01, 0.0f, 1.0f);
    return 72 + static_cast<int>(std::round(spread01 * 12.0f)); // E5 at spread 0, ~F5 at full
}

/** Pull notes into [floor, ceiling] by octave shifts (pitch class preserved). */
void fitVoicingToRegister(std::vector<int>& notes, int floorMidi, int ceilingMidi)
{
    for (int& n : notes)
    {
        while (n > ceilingMidi)
            n -= 12;
        while (n < floorMidi)
            n += 12;
    }
}

/** After register fit, separate colliding duplicate MIDI while keeping pitch classes. */
void dedupeVoicingMidi(std::vector<int>& notes, int floorMidi, int ceilingMidi)
{
    if (notes.size() < 2)
        return;
    std::sort(notes.begin(), notes.end());
    for (size_t i = 1; i < notes.size(); ++i)
    {
        if (notes[i] != notes[i - 1])
            continue;
        while (notes[i] <= notes[i - 1] && notes[i] - 12 >= floorMidi)
            notes[i] -= 12;
        if (notes[i] == notes[i - 1])
        {
            while (notes[i] <= notes[i - 1] && notes[i] + 12 <= ceilingMidi)
                notes[i] += 12;
        }
    }
    std::sort(notes.begin(), notes.end());
}

std::array<int, 4> chordSemitoneSteps(ChordQuality q)
{
    switch (q)
    {
    case ChordQuality::minor:
        return { 0, 3, 7, -1 };
    case ChordQuality::major:
        return { 0, 4, 7, -1 };
    case ChordQuality::diminished:
        return { 0, 3, 6, -1 };
    case ChordQuality::dominant7:
        return { 0, 4, 7, 10 };
    case ChordQuality::minor7:
        return { 0, 3, 7, 10 };
    case ChordQuality::major7:
        return { 0, 4, 7, 11 };
    case ChordQuality::sus2:
        return { 0, 2, 7, -1 };
    case ChordQuality::sus4:
        return { 0, 5, 7, -1 };
    default:
        return { 0, 3, 7, -1 };
    }
}

} // namespace

std::array<bool, 12> scalePitchClasses(int rootPc, ScaleType scale)
{
    std::array<bool, 12> out{};
    const auto steps = scaleIntervals(scale);
    for (int step : steps)
        out[static_cast<size_t>((rootPc + step) % 12)] = true;
    return out;
}

bool isPitchInScale(int midiNote, int rootPc, ScaleType scale)
{
    const auto pcs = scalePitchClasses(rootPc, scale);
    return pcs[static_cast<size_t>(midiNote % 12)];
}

std::vector<int> buildVoicedChord(int rootPc,
                                  ScaleType scale,
                                  int scaleDegree1Based,
                                  ChordQuality quality,
                                  int inversion,
                                  float spread01,
                                  int baseOctaveMidi)
{
    const int chordRootPc = degreeToPc(rootPc, scale, scaleDegree1Based);
    const int bassMidi = baseOctaveMidi + chordRootPc;

    std::vector<int> notes;
    const auto steps = chordSemitoneSteps(quality);
    for (int step : steps)
    {
        if (step < 0)
            continue;
        notes.push_back(bassMidi + step);
    }

    if (notes.empty())
        return notes;

    std::sort(notes.begin(), notes.end());
    inversion = std::clamp(inversion, 0, static_cast<int>(notes.size()) - 1);
    for (int i = 0; i < inversion; ++i)
    {
        const int low = notes.front();
        notes.erase(notes.begin());
        notes.push_back(low + 12);
    }

    spread01 = std::clamp(spread01, 0.0f, 1.0f);
    // Spread knob: legacy target is up to +12 semitones at spread=1, plus +12·i per upper voice.
    // Quantize the +12·spread term to whole octaves so register octave-shifts never turn chord tones
    // into foreign pitch classes (partial semitone widen broke harmony above the trap ceiling).
    const int legacySpreadSemitones = static_cast<int>(std::round(spread01 * 12.0f));
    const int extraSpreadOctaves = (legacySpreadSemitones / 12) * 12;
    for (size_t i = 1; i < notes.size(); ++i)
        notes[i] += extraSpreadOctaves + static_cast<int>(i) * 12;

    constexpr int kVoicingFloor = 24;
    const int topCeiling = spreadAwareTopCeiling(spread01);
    fitVoicingToRegister(notes, kVoicingFloor, topCeiling);
    dedupeVoicingMidi(notes, kVoicingFloor, topCeiling);

    return notes;
}

namespace
{

int voicingMatchCost(const std::vector<int>& voiced, const std::vector<int>& previous)
{
    if (previous.empty() || voiced.empty())
        return 0;

    std::vector<int> a = previous;
    std::vector<int> b = voiced;
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());

    const size_t pairs = std::min(a.size(), b.size());
    int cost = 0;
    for (size_t i = 0; i < pairs; ++i)
    {
        int c = std::abs(b[i] - a[i]);
        if (b[i] % 12 == a[i] % 12)
            c = std::max(0, c - 10);
        cost += c;
    }
    return cost;
}

bool voicingInRegister(const std::vector<int>& notes, int bassLow, int topCeiling)
{
    for (int n : notes)
    {
        if (n < bassLow || n > topCeiling)
            return false;
    }
    return true;
}

bool trapRegisterOk(const std::vector<int>& notes, int bassLow, int bassHigh, int topCeiling)
{
    if (notes.empty())
        return true;
    const auto [minIt, maxIt] = std::minmax_element(notes.begin(), notes.end());
    if (*maxIt > topCeiling)
        return false;
    if (*minIt < bassLow)
        return false;

    int bassBelow = 0;
    for (int n : notes)
        if (n <= bassHigh)
            ++bassBelow;
    if (bassBelow < 1)
        return false;

    return true;
}

/** Tight major-third-or-less stacks below C3 (common root double). */
bool hasMuddyLowCluster(const std::vector<int>& notes, int ceiling = 54, int maxSpan = 4)
{
    std::vector<int> low;
    for (int n : notes)
        if (n < ceiling)
            low.push_back(n);
    if (low.size() < 3)
        return false;
    std::sort(low.begin(), low.end());
    return (low.back() - low.front()) <= maxSpan;
}

void deMuddyLowCluster(std::vector<int>& notes)
{
    if (!hasMuddyLowCluster(notes))
        return;
    std::sort(notes.begin(), notes.end());
    const int bass = notes.front();
    for (size_t i = 1; i < notes.size(); ++i)
    {
        if (notes[i] < 54 && notes[i] - bass <= 4)
            notes[i] += 12;
    }
}

std::vector<int> shiftVoicingOctaves(std::vector<int> notes, int octaves)
{
    for (int& n : notes)
        n += octaves * 12;
    return notes;
}

} // namespace

std::vector<int> buildProgressionVoicing(int rootPc,
                                         ScaleType scale,
                                         int scaleDegree1Based,
                                         ChordQuality quality,
                                         int inversion,
                                         float spread01,
                                         int baseOctaveMidi,
                                         const std::vector<int>* previousMidi)
{
    const std::vector<int> close =
        buildVoicedChord(rootPc, scale, scaleDegree1Based, quality, inversion, spread01, baseOctaveMidi);
    if (close.empty())
        return close;

    spread01 = std::clamp(spread01, 0.0f, 1.0f);
    constexpr int kBassLow = 40;
    constexpr int kBassHigh = 64;
    const int topCeiling = spreadAwareTopCeiling(spread01);

    const bool hasPrev = previousMidi != nullptr && !previousMidi->empty();

    std::vector<int> best;
    int bestCost = 1'000'000;

    for (int shift = -4; shift <= 3; ++shift)
    {
        auto candidate = shiftVoicingOctaves(close, shift);
        deMuddyLowCluster(candidate);
        fitVoicingToRegister(candidate, kBassLow, topCeiling);
        dedupeVoicingMidi(candidate, kBassLow, topCeiling);
        if (!voicingInRegister(candidate, kBassLow, topCeiling))
            continue;
        if (!trapRegisterOk(candidate, kBassLow, kBassHigh, topCeiling))
            continue;

        const int cost = hasPrev ? voicingMatchCost(candidate, *previousMidi) : std::abs(shift);
        if (cost < bestCost)
        {
            bestCost = cost;
            best = std::move(candidate);
        }
    }

    if (best.empty())
        best = close;

    deMuddyLowCluster(best);
    fitVoicingToRegister(best, kBassLow, topCeiling);
    dedupeVoicingMidi(best, kBassLow, topCeiling);
    return best;
}

const char* scaleName(ScaleType scale)
{
    switch (scale)
    {
    case ScaleType::naturalMinor:
        return "Natural minor";
    case ScaleType::harmonicMinor:
        return "Harmonic minor";
    case ScaleType::major:
        return "Major";
    case ScaleType::phrygian:
        return "Phrygian";
    default:
        return "Scale";
    }
}

const char* chordQualitySymbol(ChordQuality q)
{
    switch (q)
    {
    case ChordQuality::minor:
        return "m";
    case ChordQuality::major:
        return "";
    case ChordQuality::diminished:
        return "dim";
    case ChordQuality::dominant7:
        return "7";
    case ChordQuality::minor7:
        return "m7";
    case ChordQuality::major7:
        return "maj7";
    case ChordQuality::sus2:
        return "sus2";
    case ChordQuality::sus4:
        return "sus4";
    default:
        return "?";
    }
}

const char* noteNameFromPc(int pc)
{
    static constexpr const char* names[] = { "C",  "C#", "D",  "D#", "E",  "F",
                                             "F#", "G",  "G#", "A",  "A#", "B" };
    pc = (pc % 12 + 12) % 12;
    return names[pc];
}

int chordRootPitchClass(int rootPc, ScaleType scale, int degree1Based)
{
    return degreeToPc(rootPc, scale, degree1Based);
}

std::string degreeLabel(int degree1Based, ChordQuality quality, ScaleType scale)
{
    const bool minorScale = scale == ScaleType::naturalMinor || scale == ScaleType::harmonicMinor
                            || scale == ScaleType::phrygian;
  (void)quality;
    static const char* majorNumerals[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    static const char* minorNumerals[] = { "i", "ii", "III", "iv", "v", "VI", "VII" };
    const int idx = (degree1Based - 1) % 7;
    if (minorScale)
        return minorNumerals[idx];
    return majorNumerals[idx];
}

} // namespace disklordz::theory