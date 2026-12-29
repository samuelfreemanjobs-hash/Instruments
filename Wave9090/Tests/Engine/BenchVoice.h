#pragma once
/** Test-only voice clone — same chain as engine::Voice with injectable destruct/OS policy. */
#include "Engine/SynthParams.h"
#include "DSP/AdsrEnvelope.h"
#include "DSP/DspUtils.h"
#include "DSP/Effects/TapeWobble.h"
#include "DSP/Filter/ZdfMultimode.h"
#include "DSP/WavetableBank.h"
#include "Engine/DestructOsPolicy.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace wave9090::test::bench
{

template <typename DestructiveStageT,
          typename Oversampler2xT,
          typename OsPolicy,
          typename TapeT = dsp::TapeWobble,
          typename FilterT = dsp::ZdfMultimode,
          bool SmoothResSub = true>
class BenchVoice final
{
public:
    static constexpr int kUnisonVoices = 7;
    static constexpr int kControlInterval = 32;

    void prepare (double sampleRate, const dsp::WavetableBank& bank) noexcept
    {
        sampleRate_ = sampleRate;
        bank_ = &bank;
        destruct_.prepare (sampleRate);
        prepareOs_(destructOs_, sampleRate);
        prepareOs_(destructOs2_, sampleRate);
        prepareOs_(destructOs3_, sampleRate);
        filterL_.prepare (sampleRate);
        filterR_.prepare (sampleRate);
        filterL_.setMode (FilterT::Mode::lowPass24);
        filterR_.setMode (FilterT::Mode::lowPass24);
        noiseLp_.prepare (sampleRate);
        noiseLp_.setMode (FilterT::Mode::lowPass12);
        tape_.prepare (sampleRate);
        dcBlocker_.prepare (sampleRate);
        ampEnv_.setSampleRate (sampleRate);
        filtEnv_.setSampleRate (sampleRate);
        pitchEnv_.setSampleRate (sampleRate);
        wtPosSmoother_.prepare (sampleRate);
        cutoffSmoother_.prepare (sampleRate);
        driveSmoother_.prepare (sampleRate);
        crushSmoother_.prepare (sampleRate);
        if constexpr (SmoothResSub)
        {
            subSmoother_.prepare (sampleRate);
            subSmoother_.setTimeMs (18.0f);
        }
        wtPosSmoother_.setTimeMs (12.0f);
        cutoffSmoother_.setTimeMs (12.0f);
        driveSmoother_.setTimeMs (6.0f);
        crushSmoother_.setTimeMs (6.0f);
    }

    void reset() noexcept
    {
        active_ = false;
        note_ = 0;
        unisonPhases_.fill (0.0);
        subPhase_ = 0.0;
        scanPhase_ = 0.0;
        filterL_.reset();
        filterR_.reset();
        destruct_.reset();
        destructOs_.reset();
        destructOs2_.reset();
        destructOs3_.reset();
        tape_.reset();
        noiseLp_.reset();
        dcBlocker_.reset();
        ampEnv_.reset();
        filtEnv_.reset();
        pitchEnv_.reset();
        fadeInSamples_ = 0;
    }

    bool isActive() const noexcept { return active_; }
    bool isRendering() const noexcept { return active_ || ampEnv_.isActive(); }
    int getNote() const noexcept { return note_; }
    float ampLevel() const noexcept { return ampEnv_.currentLevel(); }

    void start (int midiNote, float velocity, const SynthParams& p, float startFreqHz) noexcept
    {
        note_ = midiNote;
        velocity_ = std::clamp (velocity, 0.05f, 1.0f);
        targetFreq_ = startFreqHz;
        if (currentFreq_ <= 0.0f || p.glideMs <= 0.0f)
            currentFreq_ = targetFreq_;

        rng_ = static_cast<std::uint32_t> (midiNote * 9973 + 1);
        for (int u = 0; u < kUnisonVoices; ++u)
        {
            rng_ = rng_ * 1664525u + 1013904223u;
            const float rand01 = static_cast<float> (rng_ & 0xffff) / 65535.0f;
            unisonPhases_[static_cast<std::size_t> (u)] = static_cast<double> (rand01);
        }
        subPhase_ = unisonPhases_[0] * 0.37;
        scanPhase_ = 0.0;
        tape_.seed (rng_);

        applyParams (p);
        const float velCut = 0.35f + 0.65f * velocity_;
        const float cut0 = std::clamp (params_.filterCutoff * velCut, 0.0f, 1.0f);
        cutoffSmoother_.reset (cut0);
        if constexpr (SmoothResSub)
            subSmoother_.reset (params_.subLevel);
        filterL_.snapTo (cut0, params_.filterRes);
        filterR_.snapTo (cut0, params_.filterRes);
        filterL_.resetIntegrators();
        filterR_.resetIntegrators();
        noiseLp_.resetIntegrators();
        destruct_.reset();
        destructOs_.reset();
        destructOs2_.reset();
        destructOs3_.reset();
        fadeInTotal_ = static_cast<int> (sampleRate_ * 0.0055);
        fadeInSamples_ = fadeInTotal_;
        ampEnv_.noteOn();
        filtEnv_.noteOn();
        pitchEnv_.noteOn();
        active_ = true;
        controlCountdown_ = 0;
        refreshControlRateState();
        rebuildMorphForFreq (currentFreq_, params_.wtPosition);
        controlCountdown_ = kControlInterval - 1;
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
        pitchEnv_.noteOff();
    }

    void applyParams (const SynthParams& p) noexcept
    {
        params_ = p;
        ampEnv_.setParams (p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, 1.15f);
        filtEnv_.setParams (p.filtAttack, p.filtDecay, p.filtSustain, p.filtRelease, 1.0f);
        pitchEnv_.setParams (p.pitchEnvAttack, p.pitchEnvDecay, 0.0f, p.pitchEnvRelease, 1.0f);
        tape_.setMacro (p.tapeWobble);
        const auto filtMode = static_cast<typename FilterT::Mode> (std::clamp (p.filterMode, 0, 5));
        filterL_.setMode (filtMode);
        filterR_.setMode (filtMode);
        wtPosSmoother_.setTarget (p.wtPosition);
        cutoffSmoother_.setTarget (p.filterCutoff);
        if constexpr (SmoothResSub)
            subSmoother_.setTarget (p.subLevel);
        driveSmoother_.setTarget (p.drive);
        crushSmoother_.setTarget (p.crush);
    }

    void renderBlock (float* outL, float* outR, int numSamples) noexcept
    {
        if (! isRendering() || bank_ == nullptr)
            return;

        const float velAmp = 0.18f + 0.82f * std::pow (velocity_, 0.75f);
        const float velCut = 0.35f + 0.65f * velocity_;
        const float width = std::clamp (params_.stereoWidth, 0.0f, 1.0f);
        const bool destructive = params_.filterDestructive;

        auto distortFn = [&] (float x) noexcept
        {
            return destruct_.process (x, cachedDrive_, cachedCrush_, destructive);
        };

        for (int i = 0; i < numSamples; ++i)
        {
            tape_.tickSample();

            if (controlCountdown_ <= 0)
            {
                controlCountdown_ = kControlInterval;
                refreshControlRateState();
            }
            --controlCountdown_;

            glideTowardTarget();

            const float pitchEnv = pitchEnv_.process();
            const float pitchDrop = pitchEnv * params_.pitchEnvDepthCents;
            const float tapeMul = tape_.pitchMultiplier();
            const float detuneMul = std::pow (2.0f, (params_.detuneCents + tape_.subDetuneCents() + pitchDrop) / 1200.0f);
            const float baseFreq = currentFreq_ * tapeMul * detuneMul;

            scanPhase_ += (0.2 + static_cast<double> (params_.wtScan) * 6.0) / sampleRate_;
            const float wtPosRaw = std::clamp (params_.wtPosition + static_cast<float> (std::sin (scanPhase_ * 6.283185307) * params_.wtScan * 0.35f),
                                              0.0f, 1.0f);
            wtPosSmoother_.setTarget (wtPosRaw);
            const float wtPos = wtPosSmoother_.process();

            if (controlCountdown_ == kControlInterval - 1)
                rebuildMorphForFreq (baseFreq, wtPos);

            float oscLs = 0.0f;
            float oscRs = 0.0f;
            for (int u = 0; u < unisonCount_; ++u)
            {
                auto& phase = unisonPhases_[static_cast<std::size_t> (u)];
                const float sample = bank_->sampleMorphContext (phase, morphCtx_[static_cast<std::size_t> (u)]);
                phase += unisonPhaseInc_[static_cast<std::size_t> (u)];
                oscLs += sample * panL_[static_cast<std::size_t> (u)];
                oscRs += sample * panR_[static_cast<std::size_t> (u)];
            }
            oscLs *= unisonGain_;
            oscRs *= unisonGain_;

            subPhase_ += subPhaseInc_;
            const float subLevel = SmoothResSub ? subSmoother_.process() : params_.subLevel;
            const float sub = bank_->sampleSineContext (subPhase_, subMorph_) * subLevel * 0.55f;
            oscLs += sub * 0.7071f;
            oscRs += sub * 0.7071f;

            const float filtEnv = filtEnv_.process();
            const float cutRaw = (params_.filterCutoff + filtEnv * params_.filtEnvAmt) * velCut + tape_.filterCutoffOffset();
            cutoffSmoother_.setTarget (std::clamp (cutRaw, 0.0f, 1.0f));
            const float cutoff = cutoffSmoother_.process();
            const float res = params_.filterRes;

            float sampleL = filterL_.process (oscLs, cutoff, res);
            float sampleR = filterR_.process (oscRs, cutoff, res);

            cachedDrive_ = driveSmoother_.process();
            cachedCrush_ = crushSmoother_.process();

            if (octDistort_)
            {
                auto quadFn = [&] (float x) { return destructOs2_.process (x, [&] (float y) { return destructOs_.process (y, distortFn); }); };
                sampleL = destructOs3_.process (sampleL, quadFn);
                sampleR = destructOs3_.process (sampleR, quadFn);
            }
            else if (quadDistort_)
            {
                sampleL = destructOs2_.process (sampleL, [&] (float x) { return destructOs_.process (x, distortFn); });
                sampleR = destructOs2_.process (sampleR, [&] (float x) { return destructOs_.process (x, distortFn); });
            }
            else if (heavyDistort_)
            {
                sampleL = destructOs_.process (sampleL, distortFn);
                sampleR = destructOs_.process (sampleR, distortFn);
            }
            else
            {
                sampleL = distortFn (sampleL);
                sampleR = distortFn (sampleR);
            }

            const float noiseRaw = tape_.nextNoiseSample (rng_) * velocity_;
            const float noise = noiseLp_.process (noiseRaw, 0.22f, 0.05f);
            sampleL = tape_.processTape (sampleL + noise * 0.5f);
            sampleR = tape_.processTape (sampleR + noise * 0.5f);

            const float amp = ampEnv_.process() * velAmp;
            float fadeIn = 1.0f;
            if (fadeInSamples_ > 0 && fadeInTotal_ > 0)
            {
                fadeIn = 1.0f - static_cast<float> (fadeInSamples_) / static_cast<float> (fadeInTotal_);
                --fadeInSamples_;
            }
            const float gain = amp * params_.voiceGain * fadeIn;
            sampleL *= gain;
            sampleR *= gain;

            sampleL = dcBlocker_.process (sampleL);
            sampleR = dcBlocker_.process (sampleR);

            const float mid = 0.5f * (sampleL + sampleR);
            const float side = 0.5f * (sampleL - sampleR) * width;
            sampleL = mid + side;
            sampleR = mid - side;

            if (! ampEnv_.isActive())
                active_ = false;

            outL[i] += sampleL;
            outR[i] += sampleR;

            tape_.endSample();
        }
    }

private:
    void glideTowardTarget() noexcept
    {
        if (params_.glideMs <= 0.0f)
        {
            currentFreq_ = targetFreq_;
            return;
        }

        const float coef = 1.0f - std::exp (-1.0f / (0.001f + params_.glideMs * static_cast<float> (sampleRate_) * 0.001f));
        currentFreq_ += (targetFreq_ - currentFreq_) * coef;
    }

    void refreshControlRateState() noexcept
    {
        cachedDrive_ = driveSmoother_.getCurrent();
        cachedCrush_ = crushSmoother_.getCurrent();
        const bool destructiveCircuit = params_.filterDestructive;
        heavyDistort_ = OsPolicy::heavyDistort (destructiveCircuit, cachedDrive_, cachedCrush_);
        quadDistort_ = OsPolicy::quadDistort (destructiveCircuit, cachedDrive_, cachedCrush_, heavyDistort_);
        octDistort_ = OsPolicy::octDistort (destructiveCircuit, cachedDrive_, cachedCrush_);

        spreadCents_ = std::abs (params_.detuneCents) * 0.65f + params_.stereoWidth * 24.0f;
        unisonCount_ = spreadCents_ > 0.5f ? kUnisonVoices : 1;
        unisonGain_ = 1.0f / std::sqrt (static_cast<float> (unisonCount_));
    }

    void rebuildMorphForFreq (float baseFreq, float wtPos) noexcept
    {
        for (int u = 0; u < unisonCount_; ++u)
        {
            const float voiceT = unisonCount_ > 1 ? (static_cast<float> (u) / static_cast<float> (unisonCount_ - 1) * 2.0f - 1.0f) : 0.0f;
            const float cents = voiceT * spreadCents_;
            const float freq = baseFreq * std::pow (2.0f, cents / 1200.0f);
            unisonPhaseInc_[static_cast<std::size_t> (u)] = static_cast<double> (freq) / sampleRate_;
            morphCtx_[static_cast<std::size_t> (u)] = bank_->buildMorphContext (wtPos, unisonPhaseInc_[static_cast<std::size_t> (u)]);

            const float spread = voiceT * params_.stereoWidth;
            panL_[static_cast<std::size_t> (u)] = std::sqrt (std::clamp (0.5f - spread * 0.5f, 0.0f, 0.5f));
            panR_[static_cast<std::size_t> (u)] = std::sqrt (std::clamp (0.5f + spread * 0.5f, 0.0f, 0.5f));
        }

        subPhaseInc_ = (static_cast<double> (baseFreq) * 0.5) / sampleRate_;
        subMorph_ = bank_->buildMorphContext (0.0f, subPhaseInc_);
    }

    template <typename Os>
    static void prepareOs_ (Os& os, double sampleRate) noexcept
    {
        if constexpr (requires { os.prepare (sampleRate); })
            os.prepare (sampleRate);
    }

    double sampleRate_ = 44100.0;
    const dsp::WavetableBank* bank_ = nullptr;
    SynthParams params_{};
    bool active_ = false;
    int note_ = 0;
    float velocity_ = 0.0f;
    float targetFreq_ = 440.0f;
    float currentFreq_ = 440.0f;
    std::array<double, kUnisonVoices> unisonPhases_{};
    std::array<double, kUnisonVoices> unisonPhaseInc_{};
    std::array<dsp::MorphContext, kUnisonVoices> morphCtx_{};
    std::array<float, kUnisonVoices> panL_{};
    std::array<float, kUnisonVoices> panR_{};
    double subPhase_ = 0.0;
    double subPhaseInc_ = 0.0;
    dsp::MorphContext subMorph_{};
    double scanPhase_ = 0.0;
    std::uint32_t rng_ = 1;
    int fadeInSamples_ = 0;
    int fadeInTotal_ = 0;
    int controlCountdown_ = 0;
    int unisonCount_ = 1;
    float unisonGain_ = 1.0f;
    float spreadCents_ = 0.0f;
    float cachedDrive_ = 0.0f;
    float cachedCrush_ = 0.0f;
    bool heavyDistort_ = false;
    bool quadDistort_ = false;
    bool octDistort_ = false;

    FilterT filterL_{};
    FilterT filterR_{};
    FilterT noiseLp_{};
    DestructiveStageT destruct_{};
    Oversampler2xT destructOs_{};
    Oversampler2xT destructOs2_{};
    Oversampler2xT destructOs3_{};
    TapeT tape_{};
    dsp::DcBlocker dcBlocker_{};
    dsp::ParamSmoother wtPosSmoother_{};
    dsp::ParamSmoother cutoffSmoother_{};
    dsp::ParamSmoother driveSmoother_{};
    dsp::ParamSmoother crushSmoother_{};
    dsp::ParamSmoother subSmoother_{};
    dsp::AdsrEnvelope ampEnv_{};
    dsp::AdsrEnvelope filtEnv_{};
    dsp::AdsrEnvelope pitchEnv_{};
};

template <typename VoiceT>
class BenchVoiceManager final
{
public:
    static constexpr int kMaxVoices = 16;

    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;
        bank_.rebuild();
        for (auto& v : voices_)
            v.prepare (sampleRate, bank_);
    }

    void reset() noexcept
    {
        for (auto& v : voices_)
            v.reset();
    }

    void setParams (const SynthParams& p) noexcept
    {
        params_ = p;
        for (auto& v : voices_)
            if (v.isActive())
                v.applyParams (params_);
    }

    void noteOn (int note, float velocity) noexcept
    {
        VoiceT* v = findFreeVoice();
        if (v == nullptr)
            v = stealVoice();
        const float freq = static_cast<float> (440.0 * std::pow (2.0, (note - 69) / 12.0));
        v->start (note, velocity, params_, freq);
    }

    void noteOff (int note) noexcept
    {
        for (auto& v : voices_)
            if (v.isActive() && v.getNote() == note)
                v.stop (true);
    }

    void render (float* outL, float* outR, int numSamples) noexcept
    {
        std::fill (outL, outL + numSamples, 0.0f);
        std::fill (outR, outR + numSamples, 0.0f);
        for (auto& v : voices_)
            if (v.isRendering())
                v.renderBlock (outL, outR, numSamples);
    }

private:
    VoiceT* findFreeVoice() noexcept
    {
        for (auto& v : voices_)
            if (! v.isRendering())
                return &v;
        return nullptr;
    }

    VoiceT* stealVoice() noexcept
    {
        VoiceT* candidate = nullptr;
        float quietest = 1.0e9f;
        for (auto& v : voices_)
        {
            if (! v.isRendering())
                return &v;
            const float level = v.ampLevel();
            if (level < quietest)
            {
                quietest = level;
                candidate = &v;
            }
        }
        if (candidate != nullptr)
        {
            candidate->stop (false);
            return candidate;
        }
        return &voices_[0];
    }

    double sampleRate_ = 44100.0;
    dsp::WavetableBank bank_{};
    SynthParams params_{};
    std::array<VoiceT, kMaxVoices> voices_{};
};

} // namespace wave9090::test::bench
