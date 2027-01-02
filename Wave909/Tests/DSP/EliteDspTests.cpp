#include "DSP/Effects/DestructiveStage.h"
#include "DSP/OscillatorAntiAlias.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

static bool testOscillatorAntiAliasPassthrough() noexcept
{
    const double sampleRates[] = { 48000.0, 96000.0, 192000.0 };
    for (double sr : sampleRates)
    {
        // Fundamental inside bypass band: phaseInc * 2048 <= 0.55
        const double phaseIncLow = 0.55 / 2048.0 * 0.5;
        wave909::dsp::OscillatorAntiAlias aa;
        aa.reset();

        const float dc = 0.62f;
        for (int i = 0; i < 8; ++i)
        {
            const float y = aa.process (dc, phaseIncLow);
            if (std::abs (y - dc) > 1.0e-5f)
            {
                std::cerr << "osc AA low-note passthrough failed sr=" << sr << " sample=" << i << " y=" << y << '\n';
                return false;
            }
        }

        (void) sr;
    }
    return true;
}

static bool testOscillatorAntiAliasHighNoteSmoothing() noexcept
{
    wave909::dsp::OscillatorAntiAlias aa;
    aa.reset();

    const double phaseIncHigh = 2093.0 / 48000.0; // C7-class playback
    float prevIn = 0.0f;
    float prevOut = 0.0f;
    float maxOutJump = 0.0f;
    float maxInJump = 0.0f;

    for (int i = 0; i < 512; ++i)
    {
        const float input = (i % 2 == 0) ? 0.85f : -0.85f;
        const float out = aa.process (input, phaseIncHigh);
        if (i > 32)
        {
            maxInJump = std::max (maxInJump, std::abs (input - prevIn));
            maxOutJump = std::max (maxOutJump, std::abs (out - prevOut));
        }
        prevIn = input;
        prevOut = out;
    }

    if (maxOutJump >= maxInJump * 0.85f)
    {
        std::cerr << "osc AA high-note smoothing failed: outJump=" << maxOutJump << " inJump=" << maxInJump << '\n';
        return false;
    }
    return true;
}

static bool testDriveThresholdCrossing() noexcept
{
    wave909::dsp::DestructiveStage stage;
    stage.prepare (48000.0);
    stage.reset();

    float prev = 0.0f;
    float maxStep = 0.0f;
    for (int i = 0; i < 2000; ++i)
    {
        const float t = static_cast<float> (i) / 2000.0f;
        const float drive = 0.30f + t * 0.12f; // 0.30 .. 0.42 across 0.35
        const float input = std::sin (6.283185f * static_cast<float> (i) * 0.013f);
        const float out = stage.process (input, drive, 0.0f, false);
        maxStep = std::max (maxStep, std::abs (out - prev));
        prev = out;
    }

    if (maxStep > 0.35f)
    {
        std::cerr << "drive threshold crossing click too large: " << maxStep << '\n';
        return false;
    }
    return true;
}

int runEliteDspTests()
{
    if (! testOscillatorAntiAliasPassthrough())
        return EXIT_FAILURE;
    if (! testOscillatorAntiAliasHighNoteSmoothing())
        return EXIT_FAILURE;
    if (! testDriveThresholdCrossing())
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}