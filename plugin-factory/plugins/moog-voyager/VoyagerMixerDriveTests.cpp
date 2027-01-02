#include "MoogVoyagerMixerSaturation.h"
#include <cmath>
#include <iostream>

namespace
{
bool testMixerDriveSweepIsContinuous()
{
    constexpr float kRefSample = 0.5f;
    constexpr float kDriveLo = 0.99f;
    constexpr float kDriveHi = 1.05f;
    constexpr int kSteps = 600;

    float maxOutStep = 0.0f;
    float maxGainStep = 0.0f;
    float prevOut = moogvoyager::applyMixerSaturation(kRefSample, kDriveLo);
    constexpr float kEps = 1.0e-4f;
    float prevGain = (moogvoyager::applyMixerSaturation(kEps, kDriveLo)
                      - moogvoyager::applyMixerSaturation(-kEps, kDriveLo))
                     / (2.0f * kEps);

    for (int i = 1; i < kSteps; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(kSteps - 1);
        const float drive = kDriveLo + t * (kDriveHi - kDriveLo);
        const float out = moogvoyager::applyMixerSaturation(kRefSample, drive);
        maxOutStep = std::fmax(maxOutStep, std::abs(out - prevOut));
        prevOut = out;

        const float gain = (moogvoyager::applyMixerSaturation(kEps, drive)
                            - moogvoyager::applyMixerSaturation(-kEps, drive))
                           / (2.0f * kEps);
        maxGainStep = std::fmax(maxGainStep, std::abs(gain - prevGain));
        prevGain = gain;
    }

    constexpr float kMaxOutStep = 0.0025f;
    constexpr float kMaxGainStep = 0.004f;
    if (maxOutStep > kMaxOutStep || maxGainStep > kMaxGainStep)
    {
        std::cerr << "VoyagerMixerDriveTests: discontinuity maxOutStep=" << maxOutStep
                  << " maxGainStep=" << maxGainStep << " (limits " << kMaxOutStep << ", "
                  << kMaxGainStep << ")\n";
        return false;
    }
    return true;
}
} // namespace

int main()
{
    if (!testMixerDriveSweepIsContinuous())
        return 1;
    std::cout << "VoyagerMixerDriveTests: OK (mixer drive 0.99–1.05 continuous)\n";
    return 0;
}