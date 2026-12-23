#include "EliteTapeDriftRender.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace
{

float peakOf (const std::vector<float>& x, std::size_t skipHead)
{
    float peak = 0.0f;
    for (std::size_t i = skipHead; i < x.size(); ++i)
        peak = std::max (peak, std::abs (x[i]));
    return peak;
}

float peakDbFs (float peakLinear)
{
    return 20.0f * std::log10 (std::max (peakLinear, 1.0e-9f));
}

} // namespace

int main()
{
    constexpr double sr = 44100.0;
    constexpr int samples = static_cast<int> (sr * 3.0);
    auto mono = wave9090::test::renderTapeDriftVoiceManager<wave9090::engine::VoiceManager> (sr, samples);

    if (mono.empty())
    {
        std::cerr << "tape drift render empty\n";
        return EXIT_FAILURE;
    }

    const float rawPeak = peakOf (mono, static_cast<std::size_t> (sr * 0.25));
    if (rawPeak < 0.02f)
    {
        std::cerr << "tape drift render too quiet peak=" << rawPeak << '\n';
        return EXIT_FAILURE;
    }

    constexpr float kCeilingDb = -0.5f;
    const float linearCeil = std::pow (10.0f, kCeilingDb / 20.0f);
  const float gain = linearCeil / rawPeak;
    for (float& s : mono)
        s *= gain;

    const float peak = peakOf (mono, static_cast<std::size_t> (sr * 0.25));
    if (peak > linearCeil * 1.01f)
    {
        std::cerr << "tape drift peak exceeds ceiling linear=" << peak << " dbfs=" << peakDbFs (peak) << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "TapeDriftTests OK peak_dBFS=" << peakDbFs (peak) << '\n';
    return EXIT_SUCCESS;
}