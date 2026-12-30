#include "Engine/SynthEngine.h"
#include "Engine/SynthParams.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{

pluggva::SynthParams stealStressParams() noexcept
{
    pluggva::SynthParams p {};
    p.osc1Wave = pluggva::Waveform::saw;
    p.unisonAmount = 1.0f;
    p.unisonSpreadCents = 42.0f;
    p.drive = 0.75f;
    p.filterCutoff = 0.55f;
    p.filterRes = 0.45f;
    p.chorus = 0.0f;
    p.smoothFilterCutoff = true;
    p.ampAttack = 0.004f;
    p.ampSustain = 1.0f;
    return p;
}

double maxLinearJumpInRange (const std::vector<float>& mono, std::size_t start, std::size_t end) noexcept
{
    if (end <= start + 1 || start >= mono.size())
        return 0.0;
    end = std::min (end, mono.size());
    double worst = 0.0;
    for (std::size_t i = std::max<std::size_t> (1, start); i < end; ++i)
        worst = std::max (worst, static_cast<double> (std::abs (mono[i] - mono[i - 1])));
    return worst;
}

double stealWithinAttackFadeEndJumpDb (bool pass5Path) noexcept
{
    constexpr double kSr = 44100.0;
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    engine.setPass5VoiceStealForMeasurement (pass5Path);
    auto p = stealStressParams();
    engine.setParams (p);

    for (int v = 0; v < 16; ++v)
        engine.noteOn (60 + v, 0.95f);

    constexpr int kPreSteal = static_cast<int> (std::lround (0.0025 * kSr));
    constexpr int kPostSteal = static_cast<int> (std::lround (0.02 * kSr));
    std::vector<float> l (static_cast<std::size_t> (kPreSteal + kPostSteal), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    engine.render (l.data(), r.data(), kPreSteal);
    engine.noteOn (84, 0.95f);
    engine.render (l.data() + kPreSteal, r.data() + kPreSteal, kPostSteal);

    const std::size_t stealIdx = static_cast<std::size_t> (kPreSteal);
    const std::size_t rampEnd = stealIdx + static_cast<std::size_t> (std::lround (7.26e-3 * kSr));
    const std::size_t win0 = rampEnd > 24 ? rampEnd - 24 : stealIdx;
    const std::size_t win1 = std::min (l.size(), rampEnd + static_cast<std::size_t> (std::lround (2.5e-3 * kSr)));

    const double jump = maxLinearJumpInRange (l, win0, win1);
    return 20.0 * std::log10 (jump + 1.0e-12);
}

bool testStealWithinAttackFadeEndStable() noexcept
{
    const double jumpPass6 = stealWithinAttackFadeEndJumpDb (false);
    const double jumpPass5 = stealWithinAttackFadeEndJumpDb (true);

    if (jumpPass6 > jumpPass5 - 1.5)
    {
        std::cerr << "FAIL steal-within-attack fade-end jump pass6=" << jumpPass6
                  << " dB pass5/234=" << jumpPass5 << " dB (need pass6 >= 1.5 dB better)\n";
        return false;
    }
    return true;
}

bool testSameSampleChordStealNotSilent() noexcept
{
    constexpr double kSr = 44100.0;
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    engine.setPass5VoiceStealForMeasurement (false);
    auto p = stealStressParams();
    engine.setParams (p);

    for (int v = 0; v < 16; ++v)
        engine.noteOn (48 + (v % 12), 1.0f);

    for (int extra = 0; extra < 10; ++extra)
        engine.noteOn (36 + extra, 0.92f);

    std::vector<float> l (2048, 0.0f);
    std::vector<float> r (2048, 0.0f);
    engine.render (l.data(), r.data(), static_cast<int> (l.size()));

    double peakFirst64 = 0.0;
    double maxJumpFirst128 = 0.0;
    for (int i = 0; i < 64 && i < static_cast<int> (l.size()); ++i)
        peakFirst64 = std::max (peakFirst64, static_cast<double> (std::abs (l[static_cast<std::size_t> (i)])));
    for (int i = 1; i < 128 && i < static_cast<int> (l.size()); ++i)
    {
        maxJumpFirst128 = std::max (maxJumpFirst128,
                                    static_cast<double> (std::abs (l[static_cast<std::size_t> (i)]
                                                                     - l[static_cast<std::size_t> (i - 1)])));
    }

    if (peakFirst64 < 1.0e-4)
    {
        std::cerr << "FAIL same-sample chord steal: output near silence in first 64 samples\n";
        return false;
    }

    const double jumpDb = 20.0 * std::log10 (maxJumpFirst128 + 1.0e-12);
    if (jumpDb > 12.0)
    {
        std::cerr << "FAIL same-sample chord steal max jump " << jumpDb << " dB in first 128 samples\n";
        return false;
    }
    return true;
}

} // namespace

int runVoiceStealTests()
{
    if (! testStealWithinAttackFadeEndStable())
        return EXIT_FAILURE;
    if (! testSameSampleChordStealNotSilent())
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}