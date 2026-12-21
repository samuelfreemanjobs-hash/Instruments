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
    if (! testLegatoNeverJumpsToZeroSustain())
        return EXIT_FAILURE;
    std::cout << "ExpAdsrTests OK\n";
    return EXIT_SUCCESS;
}