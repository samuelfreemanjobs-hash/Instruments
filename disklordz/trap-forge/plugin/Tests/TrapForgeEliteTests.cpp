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

    auto snareNew = trapforge::renderDrumMono (snare, sampleRate, 1.0f);
    enforceEvidencePeakDbfs (snareNew, kEvidencePeakDbfs);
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

    return EXIT_SUCCESS;
}