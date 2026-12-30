// Regression: legato progression-step bus crossfade (elite pass #6).
#include "../../Products/ChordEngine/Source/PreviewSynth.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr int kBlockSize = 512;

float highPassClickEstimate(const std::vector<float>& mono, int start, int length)
{
    float z = 0.0f;
    float prevIn = 0.0f;
    float peak = 0.0f;
    const int end = std::min(static_cast<int>(mono.size()), start + length);
    for (int i = start; i < end; ++i)
    {
        const float x = mono[static_cast<size_t>(i)];
        const float hp = x - prevIn + 0.995f * z;
        z = hp;
        prevIn = x;
        peak = std::max(peak, std::abs(hp));
    }
    return peak;
}

float measureLegatoChordStepClickDbfs()
{
    disklordz::chordengine::PreviewSynth synth;
    synth.prepare(kSampleRate);

    constexpr int chordA[] = { 45, 48, 51, 57 };
    constexpr int chordB[] = { 45, 48, 53, 58 };
    constexpr float velocity = 0.9f;

    std::vector<float> mono;
    synth.reset();
    for (int n : chordA)
        synth.noteOn(n, velocity);

    const int switchAt = static_cast<int>(1.5 * kSampleRate);
    juce::AudioBuffer<float> block(2, kBlockSize);
    int written = 0;
    while (written < switchAt + static_cast<int>(0.02 * kSampleRate))
    {
        const int n = std::min(kBlockSize,
                               switchAt + static_cast<int>(0.02 * kSampleRate) - written);
        block.setSize(2, n, false, false, true);

        if (written <= switchAt && written + n > switchAt)
        {
            const int pre = switchAt - written;
            if (pre > 0)
            {
                block.setSize(2, pre, false, false, true);
                synth.render(block);
                for (int i = 0; i < pre; ++i)
                    mono.push_back(block.getSample(0, i));
                written += pre;
            }
            synth.retargetNotes(chordB, 4, velocity);
            const int post = n - pre;
            if (post > 0)
            {
                block.setSize(2, post, false, false, true);
                synth.render(block);
                for (int i = 0; i < post; ++i)
                    mono.push_back(block.getSample(0, i));
                written += post;
            }
            continue;
        }

        synth.render(block);
        for (int i = 0; i < n; ++i)
            mono.push_back(block.getSample(0, i));
        written += n;
    }

    const int clickWindow = static_cast<int>(0.006 * kSampleRate);
    const float peak = highPassClickEstimate(mono, switchAt, clickWindow);
    if (peak <= 1.0e-12f)
        return -120.0f;
    return 20.0f * static_cast<float>(std::log10(static_cast<double>(peak)));
}

} // namespace

int main()
{
    constexpr float kParentPass5LegatoClickDbfs = -15.126f;
    constexpr float kMinImprovementDb = 1.0f;

    const float measured = measureLegatoChordStepClickDbfs();
    const float required = kParentPass5LegatoClickDbfs - kMinImprovementDb;

    if (measured > required)
    {
        std::fprintf(stderr,
                     "legato step click too loud: %.3f dBFS (need <= %.3f vs pass #5 %.3f)\n",
                     static_cast<double>(measured),
                     static_cast<double>(required),
                     static_cast<double>(kParentPass5LegatoClickDbfs));
        return 1;
    }

    std::printf("legato_step_click_dbfs=%.3f pass\n", static_cast<double>(measured));
    return 0;
}