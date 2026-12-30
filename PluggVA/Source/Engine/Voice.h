#pragma once

#include "Engine/SynthParams.h"
#include "DSP/AdsrEnvelope.h"
#include "DSP/PolyBlepOscillator.h"
#include "DSP/ZdfLowpass.h"
#include "DSP/OversampledDrive.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace pluggva::engine
{

class Voice final
{
public:
    void setLegacyDriveResetOnStart (bool enabled) noexcept
    {
        legacyDriveResetOnStart_ = enabled;
    }

    /** Pass #4 unison oscillator path (single-rate polyBLEP) for offline A/B. */
    void setPass4UnisonOscPath (bool enabled) noexcept
    {
        pass4UnisonOscPath_ = enabled;
    }

    /** Pass #5 voice-steal hygiene (hard env reset, no steal crossfade) for offline A/B. */
    void setPass5VoiceStealPath (bool enabled) noexcept
    {
        pass5VoiceStealPath_ = enabled;
    }

    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;
        filter_.prepare (sampleRate);
        driveStage_.prepare (sampleRate);
        driveStage_.reset();
        for (auto& o : osc1Stack_)
            o.prepare (sampleRate);
        osc2_.prepare (sampleRate);
        ampEnv_.setSampleRate (sampleRate);
        filtEnv_.setSampleRate (sampleRate);
        cutoffSmoothCoeff_ = 1.0f - std::exp (-1.0f / (0.018f * static_cast<float> (sampleRate_)));
        macroSmoothCoeff_ = 1.0f - std::exp (-1.0f / (0.040f * static_cast<float> (sampleRate_)));
        updateStealSampleCounts();
    }

    void reset() noexcept
    {
        active_ = false;
        note_ = 0;
        filter_.reset();
        driveStage_.reset();
        for (auto& o : osc1Stack_)
            o.reset();
        osc2_.reset();
        ampEnv_.reset();
        filtEnv_.reset();
        driftPhase_ = 0.0;
        subPhase_ = 0.0;
        filtEnvCvState_ = 0.0f;
        cutoffCvState_ = 0.68f;
        macroCutoffState_ = 0.68f;
        macroResState_ = 0.22f;
        macroDriveState_ = 0.15f;
        stealCrossfadeRemaining_ = 0;
        inStealHygiene_ = false;
        stealAmpRampProgress_ = 0;
        stealStartSample_ = 0.0f;
        lastMonoOut_ = 0.0f;
    }

    bool isActive() const noexcept { return active_; }
    int getNote() const noexcept { return note_; }

    float stealPriority() const noexcept
    {
        if (! active_)
            return -1.0f;
        if (ampEnv_.isReleasing())
            return ampEnv_.getLevel();
        return 1.0f + ampEnv_.getLevel();
    }

    void start (int midiNote, float velocity, const SynthParams& p, float startFreqHz) noexcept
    {
        const bool wasActive = active_;
        note_ = midiNote;
        velocity_ = std::clamp (velocity, 0.0f, 1.0f);
        targetFreq_ = startFreqHz;
        if (currentFreq_ <= 0.0f || p.glideMs <= 0.0f)
            currentFreq_ = targetFreq_;

        driftSeed_ = static_cast<float> ((midiNote * 7919) % 1000) * 0.001f;
        subPhase_ = 0.0;

        if (wasActive)
        {
            if (pass5VoiceStealPath_)
            {
                ampEnv_.reset();
                filtEnv_.reset();
            }
            else
            {
                stealStartSample_ = lastMonoOut_;
                stealCrossfadeRemaining_ = stealCrossfadeSamplesTotal_;
                stealAmpRampProgress_ = 0;
                inStealHygiene_ = params_.smoothFilterCutoff;
                for (auto& o : osc1Stack_)
                    o.reset();
                osc2_.reset();
                filter_.reset();
                driveStage_.reset();
                ampEnv_.reset();
                filtEnv_.reset();
            }
        }
        else
        {
            stealCrossfadeRemaining_ = 0;
            inStealHygiene_ = false;
        }

        if (legacyDriveResetOnStart_)
            driveStage_.reset();

        for (auto& o : osc1Stack_)
            o.setFrequency (currentFreq_);
        osc2_.setFrequency (osc2Frequency (currentFreq_, p));

        applyParams (p);
        if (! wasActive)
        {
            cutoffCvState_ = std::clamp (p.filterCutoff, 0.0f, 1.0f);
            filtEnvCvState_ = 0.0f;
        }

        if (! wasActive)
            antiClickSamples_ = 0;
        else if (p.smoothFilterCutoff)
            antiClickSamples_ = antiClickSamplesTotal_;

        ampEnv_.noteOn();
        filtEnv_.noteOn();
        active_ = true;
    }

    void stop (bool allowTail) noexcept
    {
        if (! allowTail)
        {
            reset();
            return;
        }
        ampEnv_.noteOff();
        filtEnv_.noteOff();
    }

    void applyParams (const SynthParams& p) noexcept
    {
        params_ = p;
        ampEnv_.setParams (p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease);
        filtEnv_.setParams (p.filtAttack, p.filtDecay, p.filtSustain, p.filtRelease);
        configureUnison();
        if (! active_)
        {
            macroCutoffState_ = p.filterCutoff;
            macroResState_ = p.filterRes;
            macroDriveState_ = p.drive;
        }
    }

    void render (float& outL, float& outR) noexcept
    {
        if (! active_ && ! ampEnv_.isActive())
            return;

        glideTowardTarget();

        const float driftCents = params_.drift > 0.0f
                                   ? static_cast<float> (std::sin (driftPhase_ * 6.283185307)) * params_.drift * 12.0f
                                   : 0.0f;
        driftPhase_ += (0.15 + driftSeed_) / sampleRate_;

        const float pitchMul = std::pow (2.0f, driftCents / 1200.0f);
        const float freq = currentFreq_ * pitchMul;
        const float freq2 = osc2Frequency (freq, params_);

        configureUnison();
        const float unisonOsBias = pass4UnisonOscPath_ ? 0.0f : unisonOversampleBiasAmount();
        osc2_.setUnisonOversampleBias (pass4UnisonOscPath_ ? 0.0f : unisonOsBias * 0.65f);

        for (std::size_t i = 0; i < unisonCount_; ++i)
        {
            const float detune = unisonDetuneCents (i);
            const float f = freq * std::pow (2.0f, detune / 1200.0f);
            osc1Stack_[i].setFrequency (f);
            osc1Stack_[i].setUnisonOversampleBias (unisonOsBias);
        }
        osc2_.setFrequency (freq2 * std::pow (2.0f, params_.osc2DetuneCents / 1200.0f));

        float oscMix = 0.0f;
        for (std::size_t i = 0; i < unisonCount_; ++i)
        {
            const float v = pass4UnisonOscPath_
                              ? osc1Stack_[i].pass4Process (params_.osc1Wave, params_.pulseWidth)
                              : osc1Stack_[i].process (params_.osc1Wave, params_.pulseWidth);
            oscMix += v / static_cast<float> (unisonCount_);
        }

        oscMix *= params_.osc1Level;

        const float osc2Raw = pass4UnisonOscPath_
                                ? osc2_.pass4Process (params_.osc2Wave, params_.pulseWidth)
                                : osc2_.process (params_.osc2Wave, params_.pulseWidth);
        const float osc2Out = osc2Raw * params_.osc2Level;
        float sample = oscMix + osc2Out;

        subPhase_ += static_cast<double> (freq) * 0.5 / sampleRate_;
        if (subPhase_ >= 1.0)
            subPhase_ -= 1.0;
        const float sub = static_cast<float> (std::sin (subPhase_ * 6.283185307)) * params_.subLevel * 0.55f;
        sample += sub;

        const float filtEnv = filtEnv_.process();
        float envCutoff = filtEnv * params_.filtEnvAmt;
        if (params_.smoothFilterCutoff)
        {
            filtEnvCvState_ += (envCutoff - filtEnvCvState_) * cutoffSmoothCoeff_;
            envCutoff = filtEnvCvState_;
        }
        else
        {
            filtEnvCvState_ = envCutoff;
        }

        float macroCutoff = params_.filterCutoff;
        float macroRes = params_.filterRes;
        float macroDrive = params_.drive;
        if (params_.smoothFilterCutoff)
        {
            macroCutoffState_ += (params_.filterCutoff - macroCutoffState_) * macroSmoothCoeff_;
            macroResState_ += (params_.filterRes - macroResState_) * macroSmoothCoeff_;
            macroDriveState_ += (params_.drive - macroDriveState_) * macroSmoothCoeff_;
            macroCutoff = macroCutoffState_;
            macroRes = macroResState_;
            macroDrive = macroDriveState_;
        }
        else
        {
            macroCutoffState_ = params_.filterCutoff;
            macroResState_ = params_.filterRes;
            macroDriveState_ = params_.drive;
        }

        cutoffCvState_ = std::clamp (macroCutoff + envCutoff, 0.0f, 1.0f);
        const float cutoff = cutoffCvState_;

        filter_.setCoefficientSlew (params_.smoothFilterCutoff);
        sample = filter_.process (sample, cutoff, macroRes);

        driveStage_.setFundamentalHz (freq);
        sample = driveStage_.process (sample, macroDrive);

        if (params_.crush > 0.01f)
        {
            const float steps = 2.0f + (1.0f - params_.crush) * 62.0f;
            sample = std::round (sample * steps) / steps;
        }

        float amp = ampEnv_.process() * velocity_;
        if (params_.smoothFilterCutoff)
        {
            if (inStealHygiene_)
            {
                if (stealAmpRampProgress_ < stealAmpRampSamplesTotal_)
                {
                    amp *= static_cast<float> (stealAmpRampProgress_) / static_cast<float> (stealAmpRampSamplesTotal_);
                    ++stealAmpRampProgress_;
                }
                else
                {
                    inStealHygiene_ = false;
                }
            }
            else if (antiClickSamples_ < antiClickSamplesTotal_)
            {
                amp *= static_cast<float> (antiClickSamples_) / static_cast<float> (antiClickSamplesTotal_);
                ++antiClickSamples_;
            }
        }

        sample *= amp;

        if (stealCrossfadeRemaining_ > 0 && stealCrossfadeSamplesTotal_ > 0)
        {
            const float t = 1.0f - static_cast<float> (stealCrossfadeRemaining_) / static_cast<float> (stealCrossfadeSamplesTotal_);
            const float fadeOut = 1.0f - t;
            sample = stealStartSample_ * fadeOut + sample * t;
            --stealCrossfadeRemaining_;
        }

        lastMonoOut_ = sample;

        if (! ampEnv_.isActive())
            active_ = false;

        const float pan = (note_ % 2 == 0 ? -1.0f : 1.0f) * params_.stereoWidth;
        outL += sample * (1.0f - pan * 0.5f);
        outR += sample * (1.0f + pan * 0.5f);
    }

private:
    static float osc2Frequency (float baseFreq, const SynthParams& p) noexcept
    {
        const float octaveMul = std::pow (2.0f, static_cast<float> (p.osc2Octave));
        return baseFreq * octaveMul;
    }

    void configureUnison() noexcept
    {
        unisonCount_ = static_cast<std::size_t> (1 + std::clamp (static_cast<int> (params_.unisonAmount * 4.99f), 0, 4));
    }

    float unisonDetuneCents (std::size_t index) const noexcept
    {
        if (unisonCount_ <= 1)
            return 0.0f;

        const float spread = params_.unisonSpreadCents;
        const float norm = (static_cast<float> (index) / static_cast<float> (unisonCount_ - 1)) * 2.0f - 1.0f;
        return norm * spread;
    }

    float unisonOversampleBiasAmount() const noexcept
    {
        if (unisonCount_ <= 1)
            return 0.0f;
        return std::clamp (static_cast<float> (unisonCount_ - 1) * 0.14f, 0.0f, 0.5f);
    }

    void glideTowardTarget() noexcept
    {
        if (params_.glideMs <= 0.0f)
        {
            currentFreq_ = targetFreq_;
            return;
        }

        const float coef = 1.0f / (0.001f + params_.glideMs * static_cast<float> (sampleRate_) * 0.001f);
        currentFreq_ += (targetFreq_ - currentFreq_) * std::min (1.0f, coef);
    }

    void updateStealSampleCounts() noexcept
    {
        const auto msToSamples = [this] (float ms) noexcept {
            return std::max (1, static_cast<int> (std::lround (ms * 0.001f * sampleRate_)));
        };
        antiClickSamplesTotal_ = msToSamples (kAntiClickMs);
        stealAmpRampSamplesTotal_ = msToSamples (kStealAmpRampMs);
        stealCrossfadeSamplesTotal_ = msToSamples (kStealCrossfadeMs);
    }

    static constexpr float kAntiClickMs = 2.54f;
    static constexpr float kStealAmpRampMs = 7.26f;
    static constexpr float kStealCrossfadeMs = 7.26f;

    double sampleRate_ = 44100.0;
    SynthParams params_{};
    bool active_ = false;
    int note_ = 0;
    float velocity_ = 0.0f;
    float targetFreq_ = 440.0f;
    float currentFreq_ = 440.0f;
    float driftSeed_ = 0.0f;
    double driftPhase_ = 0.0;
    double subPhase_ = 0.0;
    std::size_t unisonCount_ = 1;
    std::array<dsp::PolyBlepOscillator, 5> osc1Stack_{};
    dsp::PolyBlepOscillator osc2_{};
    dsp::ZdfLowpass filter_{};
    dsp::OversampledDrive driveStage_{};
    dsp::AdsrEnvelope ampEnv_{};
    dsp::AdsrEnvelope filtEnv_{};
    float filtEnvCvState_ = 0.0f;
    float cutoffCvState_ = 0.68f;
    float cutoffSmoothCoeff_ = 0.02f;
    float macroSmoothCoeff_ = 0.02f;
    float macroCutoffState_ = 0.68f;
    float macroResState_ = 0.22f;
    float macroDriveState_ = 0.15f;
    bool legacyDriveResetOnStart_ = false;
    bool pass4UnisonOscPath_ = false;
    bool pass5VoiceStealPath_ = false;
    int antiClickSamplesTotal_ = 112;
    int stealAmpRampSamplesTotal_ = 320;
    int stealCrossfadeSamplesTotal_ = 240;
    int antiClickSamples_ = 0;
    int stealAmpRampProgress_ = 0;
    int stealCrossfadeRemaining_ = 0;
    bool inStealHygiene_ = false;
    float stealStartSample_ = 0.0f;
    float lastMonoOut_ = 0.0f;
};

} // namespace pluggva::engine
