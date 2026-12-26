#include "Engine/SynthEngine.h"
#include "PluginProcessor.h"
#include "Presets/FactoryPresets.h"
#include "OfflineRenderCommon.h"

#include <iostream>
#include <memory>
#include <vector>

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    {
        wave9090::engine::SynthEngine engine;
        engine.prepare (44100.0, 512);
        wave9090::SynthParams p = wave9090::presets::getFactoryPresets()[0].params;
        engine.setParams (p);
        engine.noteOn (36, 1.0f);
        std::vector<float> l (4096, 0.0f), r (4096, 0.0f);
        engine.render (l.data(), r.data(), static_cast<int> (l.size()));
        float peak = 0.0f;
        for (float s : l)
            peak = std::max (peak, std::abs (s));
        std::cout << "enginePeak=" << peak << '\n';
        if (peak < 1.0e-4f)
            return 1;
    }

    std::unique_ptr<juce::AudioProcessor> processor (createPluginFilter());
    instruments::offline::prepareProcessorForOffline (*processor, 44100.0, 512);
    processor->setCurrentProgram (0);

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 0);

    float peak = 0.0f;
    for (int i = 0; i < 200; ++i)
    {
        buffer.clear();
        juce::MidiBuffer blockMidi;
        if (i == 0)
            blockMidi = midi;
        processor->processBlock (buffer, blockMidi);
        float blockPeak = 0.0f;
        for (int s = 0; s < buffer.getNumSamples(); ++s)
            blockPeak = std::max (blockPeak, std::abs (buffer.getSample (0, s)));
        peak = std::max (peak, blockPeak);
    }

    std::cout << "processorPeak=" << peak << '\n';
    return peak > 1.0e-4f ? 0 : 1;
}