#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>

namespace junovax::dsp
{
/** MN3009-style BBD chorus (Juno I / II / I+II). */
class BbdChorus
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** mode 0 off, 1 I, 2 II, 3 I+II (dual BBD). */
    void process (float& left, float& right, int mode) noexcept;

    /** Elite harness: exact #218 chorus (#218: Hermite, wet 0.14, clock 0.06, shared I+II wet state). */
    void setMeasurementLegacy (bool enabled) noexcept { measurementLegacy_ = enabled; }

private:
    double sampleRate_ = 48000.0;
    float wetLpCoeff_ = 0.14f;
    /** Mode 3 tap II only: slightly darker to match #218 coupled-tap HF at 44.1 kHz. */
    float wetLpCoeffTap2_ = 0.14f;
    float clockNoiseLpCoeff_ = 0.06f;
    bool measurementLegacy_ = false;
    float chorusPhaseI_ = 0.0f;
    float chorusPhaseII_ = 0.0f;
    float wetLpL_ = 0.0f;
    float wetLpR_ = 0.0f;
    float wetLpL2_ = 0.0f;
    float wetLpR2_ = 0.0f;
    float clockNoiseLp_ = 0.0f;
    int delayWrite_ = 0;
    std::array<float, 4096> delayL_{};
    std::array<float, 4096> delayR_{};
    juce::Random rng_;
};
} // namespace junovax::dsp