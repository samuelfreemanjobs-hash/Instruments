#include "DSP/ExpAdsr.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
bool testZeroSustainPluckRetrigger() noexcept
{
    junovax::dsp::ExpAdsr env;
    env.setSampleRate (44100.0);
    env.setParameters (0.002f, 0.18f, 0.0f, 0.25f);

    env.noteOn();
    for (int i = 0; i < 4410; ++i)
        env.getNextSample();

    env.noteOff();
    for (int i = 0; i < 2205; ++i)
        env.getNextSample();

    const float levelBeforeRetrig = env.getCurrentLevel();
    if (levelBeforeRetrig <= 0.05f)
    {
        std::cerr << "pluck release level too low for test setup: " << levelBeforeRetrig << '\n';
        return false;
    }

    env.noteOnLegato();
    float peakAfter = levelBeforeRetrig;
    for (int i = 0; i < 800; ++i)
        peakAfter = std::max (peakAfter, env.getNextSample());

    if (peakAfter <= levelBeforeRetrig * 1.08f)
    {
        std::cerr << "zero-sustain legato retrigger did not re-attack: before=" << levelBeforeRetrig
                  << " peakAfter=" << peakAfter << '\n';
        return false;
    }
    return true;
}

bool testSoftLegatoStillReattacks() noexcept
{
    junovax::dsp::ExpAdsr env;
    env.setSampleRate (44100.0);
    env.setParameters (0.002f, 0.16f, 0.0f, 0.28f);

    env.noteOn();
    for (int i = 0; i < 2000; ++i)
        env.getNextSample();
    env.noteOff();
    for (int i = 0; i < 1200; ++i)
        env.getNextSample();

    const float before = env.getCurrentLevel();
    env.noteOnLegato (true);
    float peak = before;
    for (int i = 0; i < 600; ++i)
        peak = std::max (peak, env.getNextSample());

    if (peak <= before * 1.06f)
    {
        std::cerr << "soft legato failed to re-attack: before=" << before << " peak=" << peak << '\n';
        return false;
    }
    return true;
}

bool testSoftLegatoLowerEarlyPeakThanHard() noexcept
{
    auto runLegatoPeak = [] (bool soften) -> float
    {
        junovax::dsp::ExpAdsr env;
        env.setSampleRate (44100.0);
        env.setParameters (0.0015f, 0.16f, 0.0f, 0.28f);
        env.noteOn();
        for (int i = 0; i < 1800; ++i)
            env.getNextSample();
        const float before = env.getCurrentLevel();
        env.noteOnLegato (soften);
        float peak = before;
        for (int i = 0; i < 80; ++i)
            peak = std::max (peak, env.getNextSample());
        return peak;
    };
    const float hardPeak = runLegatoPeak (false);
    const float softPeak = runLegatoPeak (true);
    if (softPeak >= hardPeak * 0.985f)
    {
        std::cerr << "soft legato did not reduce early peak: hard=" << hardPeak << " soft=" << softPeak << '\n';
        return false;
    }
    return true;
}

bool testLegatoNeverJumpsToZeroSustain() noexcept
{
    junovax::dsp::ExpAdsr env;
    env.setSampleRate (44100.0);
    env.setParameters (0.002f, 0.12f, 0.0f, 0.3f);

    env.noteOn();
    for (int i = 0; i < 3000; ++i)
        env.getNextSample();
    env.noteOff();
    for (int i = 0; i < 1500; ++i)
        env.getNextSample();

    const float before = env.getCurrentLevel();
    env.noteOnLegato();
    const float immediately = env.getNextSample();
    if (immediately < before * 0.85f)
    {
        std::cerr << "legato retrigger dipped below release tail: before=" << before
                  << " sample0=" << immediately << '\n';
        return false;
    }
    return true;
}
} // namespace

int runExpAdsrTests()
{
    if (! testZeroSustainPluckRetrigger())
        return EXIT_FAILURE;
    if (! testSoftLegatoStillReattacks())
        return EXIT_FAILURE;
    if (! testSoftLegatoLowerEarlyPeakThanHard())
        return EXIT_FAILURE;
    if (! testLegatoNeverJumpsToZeroSustain())
        return EXIT_FAILURE;
    std::cout << "ExpAdsrTests OK\n";
    return EXIT_SUCCESS;
}