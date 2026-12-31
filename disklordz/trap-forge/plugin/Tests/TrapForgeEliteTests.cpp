#include "DrumRender.h"
#include "EliteMetrics.h"
#include "TrapForgePreset.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{

trapforge::TrapForgePreset findPreset (const juce::Array<trapforge::TrapForgePreset>& presets, const juce::String& name)
{
    for (const auto& p : presets)
        if (p.name == name)
            return p;
    return presets.getFirst();
}

void enforceEvidencePeakDbfs (std::vector<float>& mono, float peakDbfs)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));
    const float targetLin = std::pow (10.0f, peakDbfs / 20.0f);
    if (peak <= 1.0e-8f)
        return;
    const float scale = targetLin / peak;
    for (float& s : mono)
        s *= scale;
}

} // namespace

int main()
{
    constexpr double sampleRate = 48000.0;
    constexpr float kEvidencePeakDbfs = -0.5f;

    const auto presets = trapforge::loadFactoryPresets();
    const auto glide808 = findPreset (presets, "MIKE808_GLIDE");
    const auto kick = findPreset (presets, "METRO_THUMP_KICK");
    const auto snare = findPreset (presets, "SOUTHSIDE_SNARE");

    auto glideLegacy = trapforge::render808Legacy (glide808, sampleRate, 1.0f);
    auto glidePass4 = trapforge::render808Pass4Reference (glide808, sampleRate, 1.0f);
    auto glideNew = trapforge::renderDrumMono (glide808, sampleRate, 1.0f);
    enforceEvidencePeakDbfs (glideLegacy, kEvidencePeakDbfs);
    enforceEvidencePeakDbfs (glideNew, kEvidencePeakDbfs);

    const float aliasLegacy =
        trapforge::elite::fundamentalToAliasRatioDb (glideLegacy, sampleRate, 60.0f, 180.0f, 6000.0f);
    const float aliasPass4 =
        trapforge::elite::fundamentalToAliasRatioDb (glidePass4, sampleRate, 60.0f, 180.0f, 6000.0f);
    const float aliasNew =
        trapforge::elite::fundamentalToAliasRatioDb (glideNew, sampleRate, 60.0f, 180.0f, 6000.0f);

    constexpr float kMinGlideAliasImprovementDb = 5.0f;
    if (aliasNew > aliasLegacy - kMinGlideAliasImprovementDb)
    {
        std::cerr << "808 glide alias gate failed: legacy=" << aliasLegacy << " new=" << aliasNew
                  << " (need new at least " << kMinGlideAliasImprovementDb << " dB more negative)\n";
        return EXIT_FAILURE;
    }

    constexpr float kMaxAliasRegressionVsPass4Db = 1.0f;
    if (aliasNew > aliasPass4 + kMaxAliasRegressionVsPass4Db)
    {
        std::cerr << "808 pass-5 alias regression vs pass-4: pass4=" << aliasPass4 << " new=" << aliasNew
                  << " (allowed at most +" << kMaxAliasRegressionVsPass4Db << " dB vs pass-4)\n";
        return EXIT_FAILURE;
    }

    auto kickNew = trapforge::renderDrumMono (kick, sampleRate, 1.0f);
    enforceEvidencePeakDbfs (kickNew, kEvidencePeakDbfs);
    const float kickAlias =
        trapforge::elite::fundamentalToAliasRatioDb (kickNew, sampleRate, 40.0f, 200.0f, 8000.0f);
    if (kickAlias > -58.0f)
    {
        std::cerr << "kick alias regression: " << kickAlias << " dB (expected <= -58)\n";
        return EXIT_FAILURE;
    }

    auto snarePass5 = trapforge::renderSnarePass5Reference (snare, sampleRate, 1.0f);
    auto snareNew = trapforge::renderDrumMono (snare, sampleRate, 1.0f);
    enforceEvidencePeakDbfs (snarePass5, kEvidencePeakDbfs);
    enforceEvidencePeakDbfs (snareNew, kEvidencePeakDbfs);

    const float snareAliasPass5 =
        trapforge::elite::aliasEnergyAboveHzDb (snarePass5, sampleRate, 4000.0);
    const float snareAliasNew =
        trapforge::elite::aliasEnergyAboveHzDb (snareNew, sampleRate, 4000.0);
    constexpr float kMinSnareAliasImprovementDb = 3.0f;
    if (snareAliasNew > snareAliasPass5 - kMinSnareAliasImprovementDb)
    {
        std::cerr << "snare HF alias gate failed: pass5=" << snareAliasPass5 << " new=" << snareAliasNew
                  << " (need new at least " << kMinSnareAliasImprovementDb << " dB more negative)\n";
        return EXIT_FAILURE;
    }

    const float snareBodyAliasPass5 =
        trapforge::elite::fundamentalToAliasRatioDb (snarePass5, sampleRate, 120.0f, 320.0f, 4000.0f);
    const float snareBodyAliasNew =
        trapforge::elite::fundamentalToAliasRatioDb (snareNew, sampleRate, 120.0f, 320.0f, 4000.0f);
    constexpr float kMinSnareBodyAliasImprovementDb = 5.0f;
    if (snareBodyAliasNew > snareBodyAliasPass5 - kMinSnareBodyAliasImprovementDb)
    {
        std::cerr << "snare body-vs-alias gate failed: pass5=" << snareBodyAliasPass5 << " new=" << snareBodyAliasNew
                  << " (need new at least " << kMinSnareBodyAliasImprovementDb << " dB more negative)\n";
        return EXIT_FAILURE;
    }

    const float snareWire =
        trapforge::elite::wirePeakProminenceDb (snareNew,
                                                sampleRate,
                                                0.0f,
                                                0.08f,
                                                1500.0f,
                                                4000.0f,
                                                450.0f,
                                                950.0f);
    if (snareWire < 18.0f)
    {
        std::cerr << "snare wire prominence regression: " << snareWire << " dB\n";
        return EXIT_FAILURE;
    }

    constexpr double sampleRate441 = 44100.0;
    auto snarePass5_441 = trapforge::renderSnarePass5Reference (snare, sampleRate441, 1.0f);
    auto snare441 = trapforge::renderDrumMono (snare, sampleRate441, 1.0f);
    enforceEvidencePeakDbfs (snarePass5_441, kEvidencePeakDbfs);
    enforceEvidencePeakDbfs (snare441, kEvidencePeakDbfs);
    const float snareAliasPass5_441 =
        trapforge::elite::aliasEnergyAboveHzDb (snarePass5_441, sampleRate441, 4000.0);
    const float snare441Alias =
        trapforge::elite::aliasEnergyAboveHzDb (snare441, sampleRate441, 4000.0);
    if (snare441Alias > snareAliasPass5_441 - kMinSnareAliasImprovementDb)
    {
        std::cerr << "snare 44.1 kHz alias gate failed: pass5=" << snareAliasPass5_441
                  << " new=" << snare441Alias << "\n";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}