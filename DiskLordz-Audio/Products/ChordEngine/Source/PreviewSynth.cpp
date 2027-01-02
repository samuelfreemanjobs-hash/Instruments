#include "PreviewSynth.h"

#include <cmath>

namespace disklordz::chordengine
{
namespace
{
float polyBlep(float t, float dt) noexcept
{
    if (dt <= 0.0f)
        return 0.0f;

    if (t < dt)
    {
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }

    if (t > 1.0f - dt)
    {
        const float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }

    return 0.0f;
}

float bandLimitedSaw(float phase, float phaseInc) noexcept
{
    float saw = 2.0f * phase - 1.0f;
    saw -= polyBlep(phase, phaseInc);
    return saw;
}

/** Gentle bus protection; unity below ~−3 dBFS, eases toward −0.5 dBFS ceiling. */
float applyAuditionCeiling(float x) noexcept
{
    constexpr float ceiling = 0.9440608763310024f; // −0.5 dBFS
    constexpr float knee = 0.707945784384f;          // ~−3 dBFS
    const float ax = std::abs(x);
    if (ax <= knee)
        return x;
    const float sign = x < 0.0f ? -1.0f : 1.0f;
    return sign * std::tanh(ax / ceiling) * ceiling;
}

} // namespace

void PreviewSynth::prepare(double sampleRate)
{
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
    attackCoeff_ = timeConstantToCoeff(kAttackMs);
    attackRampSamples_ =
        static_cast<float>(std::max(1.0, sampleRate_ * kAttackMs * 0.001));

    const double releaseSamples = sampleRate_ * kReleaseMs * 0.001;
    releaseDecayPerSample_ =
        releaseSamples > 0.0
            ? static_cast<float>(std::exp(-1.0 / releaseSamples))
            : 0.0f;
    releaseStepPerSample_ = 1.0f - releaseDecayPerSample_;

    releaseRampSamples_ =
        static_cast<float>(std::max(1.0, sampleRate_ * kReleaseRampMs * 0.001));

    reset();
}

float PreviewSynth::timeConstantToCoeff(double ms) const noexcept
{
    if (ms <= 0.0 || sampleRate_ <= 0.0)
        return 1.0f;
    const double samples = sampleRate_ * ms * 0.001;
    return static_cast<float>(1.0 - std::exp(-1.0 / samples));
}

void PreviewSynth::reset()
{
    for (auto& v : voices_)
        v = {};
    busHistory_.fill(0.0f);
    busHistoryWriteIndex_ = 0;
    retargetXfadeSamplesTotal_ = 0;
    retargetXfadeSamplesRemaining_ = 0;
}

void PreviewSynth::beginRetargetBusCrossfade() noexcept
{
    const int len =
        static_cast<int>(std::max(1.0, sampleRate_ * kRetargetBusXfadeMs * 0.001));
    retargetXfadeSamplesTotal_ = std::min(len, kRetargetBusXfadeSamples);
    retargetXfadeSamplesRemaining_ = retargetXfadeSamplesTotal_;
}

void PreviewSynth::noteOn(int midiNote, float velocity, bool allowLegatoReuse)
{
    const float vel = juce::jlimit(0.0f, 1.0f, velocity);

    if (allowLegatoReuse)
    {
        for (auto& existing : voices_)
        {
            if (!existing.active || existing.note != midiNote)
                continue;

            existing.targetAmp = vel;
            if (existing.releasing)
            {
                existing.releasing = false;
                existing.releaseRamp = 0.0f;
            }
            return;
        }
    }

    const int idx = allocateVoice(midiNote);
    auto& v = voices_[static_cast<size_t>(idx)];
    v.active = true;
    v.releasing = false;
    v.note = midiNote;
    const double hz = juce::MidiMessage::getMidiNoteInHertz(midiNote);
    v.phaseInc = static_cast<float>(hz / sampleRate_);
    v.targetAmp = vel;
    v.amp = 0.0f;
    v.phase = 0.0f;
    v.subPhase = 0.0f;
    v.releaseRamp = 0.0f;
    v.attackProgress = 0.0f;
}

void PreviewSynth::retargetNotes(const int* midiNotes, int count, float velocity)
{
    const float vel = juce::jlimit(0.0f, 1.0f, velocity);

    bool want[128] = {};
    if (midiNotes != nullptr && count > 0)
    {
        for (int i = 0; i < count; ++i)
        {
            const int n = midiNotes[i];
            if (n >= 0 && n < 128)
                want[n] = true;
        }
    }

    bool voiceChange = false;
    for (auto& v : voices_)
    {
        if (!v.active)
            continue;
        if (v.note >= 0 && v.note < 128 && want[v.note])
            continue;
        v.releasing = true;
        v.releaseRamp = 0.0f;
        voiceChange = true;
    }

    if (midiNotes == nullptr || count <= 0)
        return;

    for (int i = 0; i < count; ++i)
    {
        bool held = false;
        for (const auto& v : voices_)
        {
            if (v.active && !v.releasing && v.note == midiNotes[i])
            {
                held = true;
                break;
            }
        }
        if (!held)
            voiceChange = true;
    }

    if (voiceChange)
        beginRetargetBusCrossfade();

    for (int i = 0; i < count; ++i)
        noteOn(midiNotes[i], vel);
}

void PreviewSynth::noteOff(int midiNote)
{
    releaseVoice(midiNote);
}

void PreviewSynth::allNotesOff()
{
    for (auto& v : voices_)
    {
        if (v.active)
        {
            v.releasing = true;
            v.releaseRamp = 0.0f;
        }
    }
}

int PreviewSynth::allocateVoice(int midiNote)
{
    for (size_t i = 0; i < voices_.size(); ++i)
        if (!voices_[i].active)
            return static_cast<int>(i);

    for (size_t i = 0; i < voices_.size(); ++i)
        if (voices_[i].note == midiNote)
            return static_cast<int>(i);

    int oldest = 0;
    for (size_t i = 1; i < voices_.size(); ++i)
    {
        if (voices_[i].releasing && !voices_[static_cast<size_t>(oldest)].releasing)
            oldest = static_cast<int>(i);
    }
    return oldest;
}

void PreviewSynth::releaseVoice(int midiNote)
{
    for (auto& v : voices_)
    {
        if (v.active && v.note == midiNote)
        {
            v.releasing = true;
            v.releaseRamp = 0.0f;
        }
    }
}

float PreviewSynth::renderVoiceSample(Voice& v) noexcept
{
    const float saw = bandLimitedSaw(v.phase, v.phaseInc);
    const float sine = std::sin(v.phase * juce::MathConstants<float>::twoPi);
    const float sub = std::sin(v.subPhase * juce::MathConstants<float>::twoPi);

    v.phase += v.phaseInc;
    if (v.phase >= 1.0f)
        v.phase -= 1.0f;

    v.subPhase += v.phaseInc * 0.5f;
    if (v.subPhase >= 1.0f)
        v.subPhase -= 1.0f;

    const bool attackSettled =
        v.releasing || v.attackProgress >= attackRampSamples_;
    const float tone =
        attackSettled ? (0.52f * saw + 0.28f * sine + 0.20f * sub)
                      : (0.65f * saw + 0.35f * sine);
    return tone * v.amp * kVoiceBaseGain;
}

void PreviewSynth::render(juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numChannels == 0 || numSamples == 0)
        return;

    buffer.clear();

    for (int sample = 0; sample < numSamples; ++sample)
    {
        float out = 0.0f;
        for (auto& v : voices_)
        {
            if (!v.active)
                continue;

            if (v.releasing)
            {
                if (v.releaseRamp < releaseRampSamples_)
                {
                    v.releaseRamp += 1.0f;
                    const float t =
                        std::min(1.0f, v.releaseRamp / releaseRampSamples_);
                    const float smooth = t * t * (3.0f - 2.0f * t);
                    v.amp *= 1.0f - releaseStepPerSample_ * smooth;
                }
                else
                {
                    v.amp *= releaseDecayPerSample_;
                }
            }
            else
            {
                if (v.attackProgress < attackRampSamples_)
                {
                    v.attackProgress += 1.0f;
                    const float t =
                        std::min(1.0f, v.attackProgress / attackRampSamples_);
                    const float smooth = t * t * (3.0f - 2.0f * t);
                    v.amp = v.targetAmp * smooth;
                }
                else
                {
                    v.amp += (v.targetAmp - v.amp) * attackCoeff_;
                }
            }

            if (v.amp < 1.0e-6f && v.releasing)
            {
                v.active = false;
                v.releasing = false;
                v.amp = 0.0f;
                continue;
            }

            out += renderVoiceSample(v);
        }

        out = applyAuditionCeiling(out);

        int delayedIndex =
            busHistoryWriteIndex_ - retargetXfadeSamplesTotal_;
        while (delayedIndex < 0)
            delayedIndex += kRetargetBusXfadeSamples;
        const float delayedBus = busHistory_[static_cast<size_t>(delayedIndex)];
        float blended = out;
        if (retargetXfadeSamplesRemaining_ > 0 && retargetXfadeSamplesTotal_ > 0)
        {
            const float t =
                static_cast<float>(retargetXfadeSamplesTotal_ - retargetXfadeSamplesRemaining_)
                / static_cast<float>(retargetXfadeSamplesTotal_);
            blended = delayedBus * (1.0f - t) + out * t;
            --retargetXfadeSamplesRemaining_;
        }

        busHistory_[static_cast<size_t>(busHistoryWriteIndex_)] = out;
        busHistoryWriteIndex_ =
            (busHistoryWriteIndex_ + 1) % kRetargetBusXfadeSamples;

        for (int ch = 0; ch < numChannels; ++ch)
            buffer.setSample(ch, sample, blended);
    }
}

} // namespace disklordz::chordengine