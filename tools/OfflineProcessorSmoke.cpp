#include "Assets/FactoryPatchLibrary.h"
#include "BinaryData.h"
#include "DSP/Tone.h"
#include "DSP/VoicePool.h"
#include "PluginProcessor.h"

#include <iostream>
#include <memory>
#include <vector>

static jdupgraded::dsp::TonePatchSet makeDirectPatches()
{
    jdupgraded::assets::RomBank bank;
    bank.loadEmbedded (BinaryData::jdupg_cleanroom_rom, static_cast<std::size_t> (BinaryData::jdupg_cleanroom_romSize));

    const auto& patch = jdupgraded::assets::FactoryPatchLibrary::getPatch (0);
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
    juce::ScopedJuceInitialiser_GUI juceInit;

    {
        jdupgraded::assets::RomBank bank;
        bank.loadEmbedded (BinaryData::jdupg_cleanroom_rom, static_cast<std::size_t> (BinaryData::jdupg_cleanroom_romSize));
        jdupgraded::dsp::TonePatch tp{};
        tp.romBank = &bank;
        tp.waveIndex = 0;
        tp.level = 1.0f;
        tp.filterCutoffNorm = 1.0f;
        tp.attackTimeSec = 0.001f;
        tp.sustainLevel = 1.0f;
        jdupgraded::dsp::Tone tone;
        tone.setSampleRate (44100.0);
        tone.applyPatch (tp);
        tone.start (60);
        std::vector<float> toneOut (4096, 0.0f);
        tone.render (toneOut.data(), toneOut.size());
        float tonePeak = 0.0f;
        for (float s : toneOut)
            tonePeak = std::max (tonePeak, std::abs (s));
        if (tonePeak < 1.0e-4f)
        {
            std::cerr << "Tone offline smoke failed peak=" << tonePeak << '\n';
            return 1;
        }
    }

    std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
    if (processor == nullptr)
        return 1;

    const double sr = 44100.0;
    const int block = 512;
    processor->setNonRealtime (true);
    processor->setPlayConfigDetails (2, 0, sr, block);
    processor->enableAllBuses();
    processor->setRateAndBufferSizeDetails (sr, block);
    processor->prepareToPlay (sr, block);
    processor->setCurrentProgram (0);

    juce::AudioBuffer<float> buffer (2, block);
    float peak = 0.0f;
    for (int blockIdx = 0; blockIdx < 200; ++blockIdx)
    {
        buffer.clear();
        juce::MidiBuffer blockMidi;
        if (blockIdx == 0)
            blockMidi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);

        processor->processBlock (buffer, blockMidi);

        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            peak = std::max (peak, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
    }

    std::cout << "OfflineProcessorSmoke peak=" << peak << '\n';
    return peak > 1.0e-4f ? 0 : 1;
}