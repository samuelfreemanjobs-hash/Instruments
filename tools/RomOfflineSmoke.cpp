#include "Assets/RomBank.h"
#include "BinaryData.h"
#include "DSP/SampleEngine.h"

#include <iostream>

int main()
{
    jdupgraded::assets::RomBank bank;
    if (! bank.loadEmbedded (BinaryData::jdupg_cleanroom_rom, static_cast<std::size_t> (BinaryData::jdupg_cleanroom_romSize)))
    {
        std::cerr << "ROM load failed: " << (bank.getLoadError() != nullptr ? bank.getLoadError() : "?") << '\n';
        return 1;
    }

    const auto sel0 = bank.selectFixedWave (0);
    const auto sel = bank.selectForNote (1, 60);
    float peak0 = 0.0f;
    if (sel0.wave != nullptr && sel0.wave->isValid())
    {
        jdupgraded::dsp::SampleEngine e0;
        e0.setWaveform (*sel0.wave);
        e0.setPitchRatio (1.0f);
        for (int i = 0; i < 4800; ++i)
            peak0 = std::max (peak0, std::abs (e0.renderSample()));
    }
    std::cout << "fixedWave0 peak=" << peak0 << '\n';
    if (sel.wave == nullptr || ! sel.wave->isValid())
    {
        std::cerr << "invalid wave selection\n";
        return 2;
    }

    jdupgraded::dsp::SampleEngine engine;
    engine.setWaveform (*sel.wave);
    engine.setPitchRatio (1.0f);

    float peak = 0.0f;
    for (int i = 0; i < 4800; ++i)
        peak = std::max (peak, std::abs (engine.renderSample()));

    std::cout << "RomOfflineSmoke peak=" << peak << " frames=" << sel.wave->numFrames << '\n';
    return peak > 1.0e-5f ? 0 : 3;
}