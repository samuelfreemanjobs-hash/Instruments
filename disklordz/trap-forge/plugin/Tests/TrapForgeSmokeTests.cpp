#include "DrumRender.h"
#include "TrapForgePreset.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
float peakOf (const std::vector<float>& mono)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));
    return peak;
}
} // namespace

int main()
{
    const auto presets = trapforge::loadFactoryPresets();
    if (presets.size() < 3)
    {
        std::cerr << "expected at least 3 factory presets, got " << presets.size() << '\n';
        return EXIT_FAILURE;
    }

    for (int i = 0; i < presets.size(); ++i)
    {
        const auto& preset = presets.getReference (i);
        const auto mono = trapforge::renderDrumMono (preset, 44100.0, 1.0f);
        if (mono.empty())
        {
            std::cerr << "empty render for preset " << preset.name << '\n';
            return EXIT_FAILURE;
        }

        const float peak = peakOf (mono);
        if (peak < 0.02f || peak > 1.0f)
        {
            std::cerr << "peak out of range for " << preset.name << ": " << peak << '\n';
            return EXIT_FAILURE;
        }

        const float ceilLin = std::pow (10.0f, preset.outputCeilingDb / 20.0f);
        if (peak > ceilLin * 1.02f)
        {
            std::cerr << "peak exceeds tx ceiling for " << preset.name << ": peak=" << peak
                      << " ceilingLin=" << ceilLin << '\n';
            return EXIT_FAILURE;
        }
    }

    const juce::String kickJson = R"({"name":"DRUMMA_KICK","cat":"KICK","rootHz":52,"pitchMod":48})";
    const auto parsedKick = juce::JSON::parse (kickJson);
    const auto kickPreset = trapforge::presetFromJson (parsedKick);
    if (kickPreset.category != trapforge::DrumCategory::kick)
    {
        std::cerr << "kick category parse failed\n";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}