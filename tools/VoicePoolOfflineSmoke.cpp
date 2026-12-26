#include "Assets/FactoryPatchLibrary.h"
#include "Assets/RomBank.h"
#include "BinaryData.h"
#include "DSP/VoicePool.h"

#include <iostream>
#include <vector>

static jdupgraded::dsp::TonePatchSet makePatches()
{
    jdupgraded::assets::RomBank bank;
    bank.loadEmbedded (BinaryData::jdupg_cleanroom_rom, static_cast<std::size_t> (BinaryData::jdupg_cleanroom_romSize));

    const auto& patch = jdupgraded::assets::FactoryPatchLibrary::getPatch (64);
    jdupgraded::dsp::TonePatchSet patches{};
    const jdupgraded::assets::RomBank* bankPtr = bank.isLoaded() ? &bank : nullptr;

    for (std::size_t t = 0; t < jdupgraded::dsp::kTonesPerVoice; ++t)
    {
        const auto& tone = patch.tones[t];
        patches[t].romBank = bankPtr;
        patches[t].multisampleSetId = tone.multisampleSetId;
        patches[t].waveIndex = tone.waveIndex;
        patches[t].coarseSemis = tone.coarseSemis;
        patches[t].level = tone.level;
        patches[t].filterCutoffNorm = tone.filterCutoffNorm;
        patches[t].filterResonanceNorm = tone.filterResonanceNorm;
        patches[t].attackTimeSec = 0.005f;
        patches[t].decayTimeSec = 0.2f;
        patches[t].sustainLevel = 0.85f;
        patches[t].releaseTimeSec = 0.35f;
    }

    return patches;
}

int main()
{
    jdupgraded::dsp::VoicePool pool;
    pool.prepare (44100.0, 512);
    pool.setDefaultPatches (makePatches());
    pool.noteOn (60, 0, 100);

    std::vector<float> out (4096, 0.0f);
    pool.render (out.data(), out.size());

    float peak = 0.0f;
    for (float s : out)
        peak = std::max (peak, std::abs (s));

    std::cout << "VoicePoolOfflineSmoke peak=" << peak << '\n';
    return peak > 1.0e-4f ? 0 : 1;
}