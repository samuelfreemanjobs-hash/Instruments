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

    void noteOn(int midiNote, float velocity, bool allowLegatoReuse = true);
    void noteOff(int midiNote);
    /** Legato progression step: release only departed notes; attack only newcomers. */
    void retargetNotes(const int* midiNotes, int count, float velocity);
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
        float subPhase = 0.0f;
        float amp = 0.0f;
        float targetAmp = 0.0f;
        float releaseRamp = 0.0f;
        float attackProgress = 0.0f;
    };

    static constexpr double kAttackMs = 4.0;
    static constexpr double kReleaseMs = 85.0;
    /** Ease into exponential release so sustain→release has continuous envelope slope. */
    static constexpr double kReleaseRampMs = 5.0;

    double sampleRate_ = 44100.0;
    float attackCoeff_ = 0.01f;
    float attackRampSamples_ = 192.0f;
    float releaseDecayPerSample_ = 0.999f;
    float releaseStepPerSample_ = 0.001f;
    float releaseRampSamples_ = 240.0f;
    static constexpr float kVoiceBaseGain = 0.15f;
    static constexpr int kRetargetBusXfadeSamples = 1024;
    static constexpr double kRetargetBusXfadeMs = 6.0;

    std::array<Voice, kMaxVoices> voices_{};
    std::array<float, kRetargetBusXfadeSamples> busHistory_{};
    int busHistoryWriteIndex_ = 0;
    int retargetXfadeSamplesTotal_ = 0;
    int retargetXfadeSamplesRemaining_ = 0;

    float renderVoiceSample(Voice& v) noexcept;
    void beginRetargetBusCrossfade() noexcept;
    float timeConstantToCoeff(double ms) const noexcept;
    int allocateVoice(int midiNote);
    void releaseVoice(int midiNote);
};

} // namespace disklordz::chordengine