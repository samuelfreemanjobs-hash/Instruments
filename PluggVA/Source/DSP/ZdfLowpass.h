#pragma once

#include <algorithm>
#include <cmath>

namespace pluggva::dsp
{

class ZdfLowpass final
{
public:
    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 44100.0;
        cutoffSlewCoeff_ = 1.0f - std::exp (-1.0f / (0.0035f * static_cast<float> (sampleRate_)));
    }

    void reset() noexcept
    {
        ic1eq_ = 0.0f;
        ic2eq_ = 0.0f;
        cutoffState_ = 0.68f;
        resonanceState_ = 0.22f;
    }

    void setCoefficientSlew (bool enabled) noexcept
    {
        coefficientSlew_ = enabled;
    }

    float process (float input, float cutoffNorm, float resonanceNorm) noexcept
    {
        return processTptTracked (input, cutoffNorm, resonanceNorm, coefficientSlew_,
                                  cutoffState_, resonanceState_, ic1eq_, ic2eq_,
                                  sampleRate_, cutoffSlewCoeff_);
    }

    /** Pre–elite hand-rolled ZDF with heavy tanh in the feedback path. */
    static float legacyProcess (float input, float cutoffNorm, float resonanceNorm,
                                double sampleRate, float& ic1eq, float& ic2eq) noexcept
    {
        float cState = cutoffNorm;
        float rState = resonanceNorm;
        const float coef = 1.0f - std::exp (-1.0f / (0.0035f * static_cast<float> (sampleRate)));
        return processPass3EliteInternal (input, cutoffNorm, resonanceNorm, false, cState, rState, ic1eq, ic2eq,
                                        true, sampleRate, coef);
    }

    /** Pass #3 elite path (pre–pass-4 resonance tracking) for offline A/B. */
    static float pass3EliteProcess (float input, float cutoffNorm, float resonanceNorm,
                                  double sampleRate, float& ic1eq, float& ic2eq) noexcept
    {
        float cState = cutoffNorm;
        float rState = resonanceNorm;
        const float coef = 1.0f - std::exp (-1.0f / (0.0035f * static_cast<float> (sampleRate)));
        return processPass3EliteInternal (input, cutoffNorm, resonanceNorm, false, cState, rState, ic1eq, ic2eq,
                                          false, sampleRate, coef);
    }

private:
    /** TPT damping `R2` (1/Q): low at high resonance for self-sustain without pass #3 tanh blow-up. */
    static float mapResonanceToR2 (float resonanceNorm) noexcept
    {
        resonanceNorm = std::clamp (resonanceNorm, 0.0f, 1.0f);
        const float t = 1.0f - resonanceNorm;
        return std::max (6.0e-6f, std::pow (t, 4.4f) * 0.56f);
    }

    /** JUCE / Cytomic TPT SVF — lowpass output with accurate resonance frequency. */
    static float processTptTracked (float input, float cutoffNorm, float resonanceNorm,
                                  bool slew, float& cState, float& rState,
                                  float& s1, float& s2,
                                  double sampleRate,
                                  float slewCoeff) noexcept
    {
        cutoffNorm = std::clamp (cutoffNorm, 0.0f, 1.0f);
        resonanceNorm = std::clamp (resonanceNorm, 0.0f, 1.0f);

        if (slew)
        {
            cState += (cutoffNorm - cState) * slewCoeff;
            rState += (resonanceNorm - rState) * slewCoeff;
        }
        else
        {
            cState = cutoffNorm;
            rState = resonanceNorm;
        }

        const float fcHz = 20.0f + std::pow (cState, 2.2f) * 19800.0f;
        const float g = std::tan (3.14159265f * fcHz / static_cast<float> (sampleRate));
        const float R2 = mapResonanceToR2 (rState);
        const float h = 1.0f / (1.0f + R2 * g + g * g);

        const float yHP = h * (input - s1 * (g + R2) - s2);
        const float yBP = yHP * g + s1;
        s1 = yHP * g + yBP;
        const float yLP = yBP * g + s2;
        s2 = yBP * g + yLP;

        if (std::abs (yLP) > 1.35f)
            return std::tanh (yLP) * 1.35f;

        return yLP;
    }

    static float processPass3EliteInternal (float input, float cutoffNorm, float resonanceNorm,
                                          bool slew, float& cState, float& rState,
                                          float& ic1eq, float& ic2eq,
                                          bool legacyFeedback,
                                          double sampleRate,
                                          float slewCoeff) noexcept
    {
        cutoffNorm = std::clamp (cutoffNorm, 0.0f, 1.0f);
        resonanceNorm = std::clamp (resonanceNorm, 0.0f, 1.0f);

        if (slew)
        {
            cState += (cutoffNorm - cState) * slewCoeff;
            rState += (resonanceNorm - rState) * slewCoeff;
        }
        else
        {
            cState = cutoffNorm;
            rState = resonanceNorm;
        }

        const float fcHz = 20.0f + std::pow (cState, 2.2f) * 19800.0f;
        const float g = std::tan (3.14159265f * fcHz / static_cast<float> (sampleRate));
        const float k = std::max (0.08f, 2.0f * (1.0f - rState * 0.94f));

        float feedback = ic2eq;
        if (legacyFeedback)
        {
            feedback = std::tanh (ic2eq * (1.0f + rState * 5.0f));
            feedback *= rState * 1.25f;
        }
        else
        {
            if (std::abs (feedback) > 1.4f)
                feedback = std::tanh (feedback) * 1.4f;
            feedback *= rState * 1.05f;
        }

        const float x = input - feedback;

        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float a3 = g * a2;

        const float v3 = x - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;

        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;

        return v2;
    }

    double sampleRate_ = 44100.0;
    float ic1eq_ = 0.0f;
    float ic2eq_ = 0.0f;
    float cutoffState_ = 0.68f;
    float resonanceState_ = 0.22f;
    float cutoffSlewCoeff_ = 0.02f;
    bool coefficientSlew_ = true;
};

} // namespace pluggva::dsp