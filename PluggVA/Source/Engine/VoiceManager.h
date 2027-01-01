#pragma once

#include "Engine/Voice.h"

#include <array>
#include <cmath>

namespace pluggva::engine
{

class VoiceManager final
{
public:
    static constexpr int kMaxVoices = 16;

    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;
        for (auto& v : voices_)
            v.prepare (sampleRate);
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

    void setLegacyStealForMeasurement (bool enabled) noexcept
    {
        legacySteal_ = enabled;
        for (auto& v : voices_)
            v.setLegacyDriveResetOnStart (enabled);
    }

    void setPass4UnisonOscForMeasurement (bool enabled) noexcept
    {
        for (auto& v : voices_)
            v.setPass4UnisonOscPath (enabled);
    }

    void setPass5SquareUnisonBaselineForMeasurement (bool enabled) noexcept
    {
        for (auto& v : voices_)
            v.setPass5SquareUnisonBaselineForMeasurement (enabled);
    }

    void noteOn (int note, float velocity) noexcept
    {
        Voice* v = findFreeVoice();
        if (v == nullptr)
            v = legacySteal_ ? &voices_[0] : stealVoice();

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
        for (int i = 0; i < numSamples; ++i)
        {
            float l = 0.0f;
            float r = 0.0f;
            for (auto& v : voices_)
                v.render (l, r);

            outL[i] += l;
            outR[i] += r;
        }
    }

private:
    Voice* findFreeVoice() noexcept
    {
        for (auto& v : voices_)
            if (! v.isActive())
                return &v;
        return nullptr;
    }

    Voice* stealVoice() noexcept
    {
        Voice* best = &voices_[0];
        float bestPri = best->stealPriority();
        for (auto& v : voices_)
        {
            const float pri = v.stealPriority();
            if (pri < bestPri)
            {
                bestPri = pri;
                best = &v;
            }
        }
        return best;
    }

    double sampleRate_ = 44100.0;
    SynthParams params_{};
    std::array<Voice, kMaxVoices> voices_{};
    bool legacySteal_ = false;
};

} // namespace pluggva::engine
