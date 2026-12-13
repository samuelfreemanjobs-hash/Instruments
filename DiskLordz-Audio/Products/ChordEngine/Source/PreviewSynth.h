#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <vector>

namespace disklordz::chordengine
{

/** Lightweight poly preview synth (RT-safe, fixed voice count). */
class PreviewSynth
{
public:
    static constexpr int kMaxVoices = 12;

    void prepare(double sampleRate);
    void reset();

    void noteOn(int midiNote, float velocity);
    void noteOff(int midiNote);
    void allNotesOff();

    void render(juce::AudioBuffer<float>& buffer);

private:
    struct Voice
    {
        bool active = false;
        bool releasing = false;
        int note = 0;
        float phase = 0.0f;
        float phaseInc = 0.0f;
        float amp = 0.0f;
        float targetAmp = 0.0f;
    };

    static constexpr double kAttackMs = 4.0;
    static constexpr double kReleaseMs = 85.0;

    double sampleRate_ = 44100.0;
    float attackCoeff_ = 0.01f;
    float releaseCoeff_ = 0.01f;
    std::array<Voice, kMaxVoices> voices_{};

    float timeConstantToCoeff(double ms) const noexcept;
    int allocateVoice(int midiNote);
    void releaseVoice(int midiNote);
};

} // namespace disklordz::chordengine