#include "DSP/PolyBlepOscillator.h"
#include "Presets/FactoryPresets.h"
#include "Presets/PresetAgent.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace
{

float midiToHz (int note) noexcept
{
    return static_cast<float> (440.0 * std::pow (2.0, (note - 69) / 12.0));
}

float renderRms (pluggva::dsp::PolyBlepOscillator& osc, pluggva::Waveform wave, int steadySamples) noexcept
{
    constexpr int kWarmup = 4096;
    for (int i = 0; i < kWarmup; ++i)
        (void) osc.process (wave, 0.5f);

    double sumSq = 0.0;
    for (int i = 0; i < steadySamples; ++i)
    {
        const float s = osc.process (wave, 0.5f);
        sumSq += static_cast<double> (s) * static_cast<double> (s);
    }
    return static_cast<float> (std::sqrt (sumSq / static_cast<double> (steadySamples)));
}

bool testSawLevelFlatnessSweep() noexcept
{
    constexpr double kSr = 48000.0;
    constexpr int kSteady = 9600;
    std::vector<float> rmsProd;
    std::vector<int> notes;

    for (int note = 24; note <= 96; ++note)
    {
        pluggva::dsp::PolyBlepOscillator osc;
        osc.prepare (kSr);
        osc.setFrequency (midiToHz (note));
        notes.push_back (note);
        rmsProd.push_back (renderRms (osc, pluggva::Waveform::saw, kSteady));
    }

    const float medianRms = [&rmsProd]()
    {
        auto sorted = rmsProd;
        std::nth_element (sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t> (sorted.size() / 2), sorted.end());
        return sorted[sorted.size() / 2];
    }();

    for (std::size_t i = 0; i < rmsProd.size(); ++i)
    {
        const float relDb = 20.0f * std::log10 ((rmsProd[i] + 1.0e-9f) / (medianRms + 1.0e-9f));
        if (relDb < -6.0f)
        {
            std::cerr << "FAIL saw level dip MIDI " << notes[i] << " (" << midiToHz (notes[i]) << " Hz): "
                      << relDb << " dB vs sweep median\n";
            return false;
        }
    }

    // E4 crossfade band (~80–600 Hz): production vs pass4 within 2 dB RMS.
    for (int note = 36; note <= 72; ++note)
    {
        pluggva::dsp::PolyBlepOscillator oscProd;
        pluggva::dsp::PolyBlepOscillator oscPass4;
        oscProd.prepare (kSr);
        oscPass4.prepare (kSr);
        const float hz = midiToHz (note);
        oscProd.setFrequency (hz);
        oscPass4.setFrequency (hz);
        const float rmsP = renderRms (oscProd, pluggva::Waveform::saw, kSteady);
        const float rms4 = [&]() {
            constexpr int kWarmup = 4096;
            for (int i = 0; i < kWarmup; ++i)
                (void) oscPass4.pass4Process (pluggva::Waveform::saw, 0.5f);
            double sumSq = 0.0;
            for (int i = 0; i < kSteady; ++i)
            {
                const float s = oscPass4.pass4Process (pluggva::Waveform::saw, 0.5f);
                sumSq += static_cast<double> (s) * static_cast<double> (s);
            }
            return static_cast<float> (std::sqrt (sumSq / static_cast<double> (kSteady)));
        }();
        const float deltaDb = 20.0f * std::log10 ((rmsP + 1.0e-9f) / (rms4 + 1.0e-9f));
        if (std::abs (deltaDb) > 2.5f)
        {
            std::cerr << "FAIL saw RMS mismatch MIDI " << note << " (" << hz << " Hz): " << deltaDb
                      << " dB prod vs pass4\n";
            return false;
        }
    }

    // Explicit E4 (~MIDI 64) must not hollow out (audit cancellation zone).
    {
        pluggva::dsp::PolyBlepOscillator osc;
        osc.prepare (kSr);
        osc.setFrequency (midiToHz (64));
        const float rmsE4 = renderRms (osc, pluggva::Waveform::saw, kSteady);
        if (rmsE4 < medianRms * 0.5f)
        {
            std::cerr << "FAIL E4 RMS " << rmsE4 << " vs median " << medianRms << '\n';
            return false;
        }
    }

    return true;
}

float renderUnisonStackRms (bool pass4, int midiNote) noexcept
{
    constexpr double kSr = 48000.0;
    constexpr float spread = 38.0f;
    constexpr int voices = 5;
    const float f0 = midiToHz (midiNote);
    pluggva::dsp::PolyBlepOscillator stack[5];
    for (auto& o : stack)
        o.prepare (kSr);
    for (int i = 0; i < voices; ++i)
    {
        const float norm = (static_cast<float> (i) / static_cast<float> (voices - 1)) * 2.0f - 1.0f;
        const float f = f0 * std::pow (2.0f, norm * spread / 1200.0f);
        stack[i].setFrequency (f);
        if (! pass4)
            stack[i].setUnisonOversampleBias (0.42f);
    }
    constexpr int kWarmup = 4096;
    constexpr int kSteady = 9600;
    for (int s = 0; s < kWarmup; ++s)
    {
        float acc = 0.0f;
        for (int i = 0; i < voices; ++i)
            acc += pass4 ? stack[i].pass4Process (pluggva::Waveform::saw, 0.5f)
                         : stack[i].process (pluggva::Waveform::saw, 0.5f);
        (void) acc;
    }
    double sumSq = 0.0;
    for (int s = 0; s < kSteady; ++s)
    {
        float acc = 0.0f;
        for (int i = 0; i < voices; ++i)
            acc += pass4 ? stack[i].pass4Process (pluggva::Waveform::saw, 0.5f)
                         : stack[i].process (pluggva::Waveform::saw, 0.5f);
        const float mono = acc * 0.2f;
        sumSq += static_cast<double> (mono) * static_cast<double> (mono);
    }
    return static_cast<float> (std::sqrt (sumSq / static_cast<double> (kSteady)));
}

bool testLowUnisonHarmonicBrightness() noexcept
{
    for (int note : { 36, 40, 48 })
    {
        const float rmsP = renderUnisonStackRms (false, note);
        const float rms4 = renderUnisonStackRms (true, note);
        const float deltaDb = 20.0f * std::log10 ((rmsP + 1e-9f) / (rms4 + 1e-9f));
        if (deltaDb < -3.0f)
        {
            std::cerr << "FAIL low unison MIDI " << note << " brightness " << deltaDb << " dB vs pass4\n";
            return false;
        }
    }
    return true;
}

} // namespace

int main()
{
    if (pluggva::presets::getFactoryPresets().size()
        != pluggva::presets::agent::kFactoryPresetCount)
    {
        std::cerr << "expected 512 factory presets, got "
                  << pluggva::presets::getFactoryPresets().size() << '\n';
        return EXIT_FAILURE;
    }

    pluggva::dsp::PolyBlepOscillator osc;
    osc.prepare (48000.0);
    osc.setFrequency (220.0f);

    float peak = 0.0f;
    float sum = 0.0f;
    constexpr int kSamples = 4800;
    for (int i = 0; i < kSamples; ++i)
    {
        const float s = osc.process (pluggva::Waveform::saw, 0.5f);
        peak = std::max (peak, std::abs (s));
        sum += s;
    }

    if (peak <= 0.05f || peak > 1.2f)
    {
        std::cerr << "saw peak out of range: " << peak << '\n';
        return EXIT_FAILURE;
    }

    const float mean = sum / static_cast<float> (kSamples);
    if (std::abs (mean) > 0.08f)
    {
        std::cerr << "saw DC offset too high: " << mean << '\n';
        return EXIT_FAILURE;
    }

    if (! testSawLevelFlatnessSweep())
        return EXIT_FAILURE;

    if (! testLowUnisonHarmonicBrightness())
        return EXIT_FAILURE;

    extern int runVoiceStealTests();
    if (runVoiceStealTests() != EXIT_SUCCESS)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}