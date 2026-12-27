#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace junovax::dsp
{
/** Exponential ADSR (Juno-style punch, click-aware retrigger). */
class ExpAdsr
{
public:
    void setSampleRate (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        recalcCoeffs();
    }

    void setParameters (float attackSec, float decaySec, float sustain, float releaseSec) noexcept
    {
        attackSec = juce::jmax (0.0005f, attackSec);
        decaySec = juce::jmax (0.0005f, decaySec);
        releaseSec = juce::jmax (0.0005f, releaseSec);
        sustainLevel_ = juce::jlimit (0.0f, 1.0f, sustain);

        attackSec_ = attackSec;
        decaySec_ = decaySec;
        releaseSec_ = releaseSec;
        recalcCoeffs();
    }

    void reset() noexcept
    {
        stage_ = Stage::idle;
        level_ = 0.0f;
    }

    bool isActive() const noexcept
    {
        return stage_ != Stage::idle;
    }

    float getCurrentLevel() const noexcept
    {
        return level_;
    }

    void noteOn() noexcept
    {
        legatoAttack_ = false;
        stage_ = Stage::attack;
        if (level_ < 1.0e-5f)
            level_ = 0.0f;
    }

    /** Same-note legato: exponential re-attack from current level (incl. zero-sustain plucks). */
    void noteOnLegato (bool softenAttack = true) noexcept
    {
        legatoAttack_ = softenAttack;
        stage_ = Stage::attack;
        if (level_ < 1.0e-5f)
            level_ = 0.0f;
    }

    /** Elite A/B only: pre-fix legato that skipped re-attack during decay/sustain/release. */
    void noteOnLegatoLegacySkip() noexcept
    {
        if (stage_ == Stage::sustain || stage_ == Stage::decay)
            return;
        if (stage_ == Stage::release && level_ > sustainLevel_ * 0.45f)
        {
            stage_ = Stage::sustain;
            return;
        }
        noteOn();
    }

    void noteOff() noexcept
    {
        if (stage_ != Stage::idle)
            stage_ = Stage::release;
    }

    float getNextSample() noexcept
    {
        switch (stage_)
        {
            case Stage::attack:
            {
                float coeff = attackCoeff_;
                if (legatoAttack_)
                {
                    // Softer choke on held same-note retriggers: scale attack rate by headroom so
                    // release-tail retriggers do not punch +2–3 dB over the local body (trap leads).
                    const float headroom = juce::jmax (0.0f, 1.0f - level_);
                    coeff *= juce::jlimit (0.08f, 0.38f, headroom * 1.02f);
                }
                level_ += (1.0f - level_) * coeff;
                if (level_ > 0.9995f)
                {
                    level_ = 1.0f;
                    stage_ = Stage::decay;
                    legatoAttack_ = false;
                }
                break;
            }
            case Stage::decay:
            {
                level_ += (sustainLevel_ - level_) * decayCoeff_;
                if (std::abs (level_ - sustainLevel_) < 1.0e-4f)
                {
                    level_ = sustainLevel_;
                    stage_ = Stage::sustain;
                }
                break;
            }
            case Stage::sustain:
                break;
            case Stage::release:
            {
                level_ += (0.0f - level_) * releaseCoeff_;
                if (level_ < 1.0e-5f)
                {
                    level_ = 0.0f;
                    stage_ = Stage::idle;
                }
                break;
            }
            case Stage::idle:
            default:
                level_ = 0.0f;
                break;
        }
        return level_;
    }

private:
    enum class Stage
    {
        idle,
        attack,
        decay,
        sustain,
        release
    };

    void recalcCoeffs() noexcept
    {
        const float sr = static_cast<float> (sampleRate_);
        attackCoeff_ = 1.0f - std::exp (-1.0f / (attackSec_ * sr));
        decayCoeff_ = 1.0f - std::exp (-1.0f / (decaySec_ * sr));
        releaseCoeff_ = 1.0f - std::exp (-1.0f / (releaseSec_ * sr));
    }

    double sampleRate_ = 44100.0;
    float attackSec_ = 0.01f;
    float decaySec_ = 0.2f;
    float releaseSec_ = 0.4f;
    float sustainLevel_ = 0.75f;
    float attackCoeff_ = 0.01f;
    float decayCoeff_ = 0.01f;
    float releaseCoeff_ = 0.01f;
    Stage stage_ = Stage::idle;
    float level_ = 0.0f;
    bool legatoAttack_ = false;
};
} // namespace junovax::dsp