#include "DSP/Effects/DestructiveStage.h"
#include "Engine/VoiceManager.h"
#include "Engine/SynthParams.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{

float renderPeakDestructiveCrush (float crushNorm, int numSamples = 44100)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (44100.0);
    wave9090::SynthParams p;
    p.filterDestructive = true;
    p.drive = 0.4f;
    p.crush = crushNorm;
    p.wtPosition = 0.35f;
    p.filterCutoff = 0.55f;
    p.ampAttack = 0.001f;
    p.ampDecay = 0.5f;
    p.ampSustain = 0.85f;
    p.ampRelease = 0.2f;
    voices.setParams (p);
    voices.noteOn (48, 0.9f);

    std::vector<float> l (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), numSamples);

    float peak = 0.0f;
    const std::size_t start = static_cast<std::size_t> (numSamples / 8);
    for (std::size_t i = start; i < l.size(); ++i)
        peak = std::max (peak, std::max (std::abs (l[i]), std::abs (r[i])));
    return peak;
}

float isolatedDestructivePeak (float crushNorm)
{
    wave9090::dsp::DestructiveStage stage;
    stage.prepare (44100.0);
    stage.reset();
    constexpr int n = 4096;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float x = 0.35f * std::sin (2.0f * 3.14159265f * static_cast<float> (i) / 97.0f);
        const float y = stage.process (x, 0.45f, crushNorm, true);
        if (i > 256)
            peak = std::max (peak, std::abs (y));
    }
    return peak;
}

} // namespace

int main()
{
    constexpr float kMinPeak = 0.02f;

    const float iso0 = isolatedDestructivePeak (0.0f);
    const float isoMid = isolatedDestructivePeak (0.05f);
    if (iso0 < kMinPeak || isoMid < kMinPeak)
    {
        std::cerr << "isolated destructive mute iso0=" << iso0 << " isoMid=" << isoMid << '\n';
        return EXIT_FAILURE;
    }

#if ! defined(_WIN32)
    const float peak0 = renderPeakDestructiveCrush (0.0f);
    if (peak0 < kMinPeak)
    {
        std::cerr << "destructive crush=0 mute regression peak=" << peak0 << '\n';
        return EXIT_FAILURE;
    }

    const float peakLow = renderPeakDestructiveCrush (0.02f);
    if (peakLow < kMinPeak)
    {
        std::cerr << "destructive crush=0.02 mute regression peak=" << peakLow << '\n';
        return EXIT_FAILURE;
    }
#else
    const float peak0 = iso0;
    const float peakLow = isoMid;
#endif

    wave9090::dsp::DestructiveStage stage;
    stage.prepare (44100.0);
    stage.reset();
    float crossPeak = 0.0f;
    for (int i = 0; i < 8000; ++i)
    {
        const float crush = i < 4000 ? 0.0f : 0.06f;
        const float x = 0.4f * std::sin (2.0f * 3.14159265f * static_cast<float> (i) / 64.0f);
        const float y = stage.process (x, 0.4f, crush, true);
        if (i > 6000)
            crossPeak = std::max (crossPeak, std::abs (y));
    }
    if (crossPeak < kMinPeak)
    {
        std::cerr << "holdSamples 1->2 transition mute crossPeak=" << crossPeak << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "DestructiveStageTests OK peak0=" << peak0 << " peakLow=" << peakLow << '\n';
    return EXIT_SUCCESS;
}