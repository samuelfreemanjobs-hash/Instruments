#pragma once

#include <algorithm>
#include <cmath>

namespace pluggva::dsp
{

class AdsrEnvelope final
{
public:
    enum class Stage { idle, attack, decay, sustain, release };

    void setSampleRate (double sr) noexcept
    {
        sampleRate_ = sr > 0.0 ? sr : 44100.0;
        updateCoeffs();
    }

    void setParams (float a, float d, float s, float r) noexcept
    {
        attackSec_ = std::max (0.001f, a);
        decaySec_ = std::max (0.001f, d);
        sustain_ = std::clamp (s, 0.0f, 1.0f);
        releaseSec_ = std::max (0.001f, r);
        updateCoeffs();
    }

    void noteOn() noexcept { stage_ = Stage::attack; }

    void noteOff() noexcept
    {
        if (stage_ != Stage::idle)
            stage_ = Stage::release;
    }

    void reset() noexcept
    {
        stage_ = Stage::idle;
        level_ = 0.0f;
    }

    bool isActive() const noexcept { return stage_ != Stage::idle; }

    float getLevel() const noexcept { return level_; }

    bool isReleasing() const noexcept { return stage_ == Stage::release; }

    float process() noexcept
    {
        switch (stage_)
        {
            case Stage::attack:
                level_ += (1.0f - level_) * attackCoeff_;
                if (level_ >= 0.9995f)
                {
                    level_ = 1.0f;
                    stage_ = Stage::decay;
                }
                break;
            case Stage::decay:
                level_ += (sustain_ - level_) * decayCoeff_;
                if (std::abs (level_ - sustain_) < 1.0e-4f)
                {
                    level_ = sustain_;
                    stage_ = Stage::sustain;
                }
                break;
            case Stage::sustain:
                break;
            case Stage::release:
                level_ += (0.0f - level_) * releaseCoeff_;
                if (level_ <= 1.0e-5f)
                {
                    level_ = 0.0f;
                    stage_ = Stage::idle;
                }
                break;
            case Stage::idle:
                level_ = 0.0f;
                break;
        }
        return level_;
    }

private:
    void updateCoeffs() noexcept
    {
        const auto tauCoeff = [this] (float seconds) noexcept {
            seconds = std::max (0.001f, seconds);
            return 1.0f - std::exp (-1.0f / (seconds * static_cast<float> (sampleRate_)));
        };
        attackCoeff_ = tauCoeff (attackSec_);
        decayCoeff_ = tauCoeff (decaySec_);
        releaseCoeff_ = tauCoeff (releaseSec_);
    }

    double sampleRate_ = 44100.0;
    float attackSec_ = 0.01f;
    float decaySec_ = 0.2f;
    float sustain_ = 0.8f;
    float releaseSec_ = 0.4f;
    float attackCoeff_ = 0.01f;
    float decayCoeff_ = 0.01f;
    float releaseCoeff_ = 0.01f;
    float level_ = 0.0f;
    Stage stage_ = Stage::idle;
};

} // namespace pluggva::dsp
