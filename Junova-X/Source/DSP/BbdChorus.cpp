#include "BbdChorus.h"

namespace junovax::dsp
{
namespace
{
/** Triangle LFO in [-1, 1] (Juno chorus I/II). */
float triangle01 (float phase) noexcept
{
    return 1.0f - 4.0f * std::abs (phase - 0.5f);
}

float hermite4 (float y0, float y1, float y2, float y3, float t) noexcept
{
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + c0;
}

float readDelayHermite (const std::array<float, 4096>& buf, int writeIndex, float delaySamples) noexcept
{
    const int cap = static_cast<int> (buf.size());
    delaySamples = juce::jmax (2.0f, delaySamples);
    const int base = static_cast<int> (delaySamples);
    const float frac = delaySamples - static_cast<float> (base);

    auto at = [&] (int offset) -> float
    {
        const int idx = (writeIndex - offset + cap) % cap;
        return buf[static_cast<std::size_t> (idx)];
    };

    return hermite4 (at (base + 1), at (base), at (base - 1), at (base - 2), frac);
}

float onePoleLowpass (float in, float& state, float coeff) noexcept
{
    state += coeff * (in - state);
    return state;
}

void modulateDelay (const std::array<float, 4096>& buf,
                    int writeIndex,
                    float centerMs,
                    float swingMs,
                    float mod,
                    double sampleRate,
                    float wetCoeff,
                    float& wetLp,
                    float& out) noexcept
{
    const float sr = static_cast<float> (sampleRate);
    const float centerSamples = centerMs * 0.001f * sr;
    const float halfSwing = 0.5f * swingMs * 0.001f * sr;
    const float d = centerSamples + halfSwing * mod;
    out = readDelayHermite (buf, writeIndex, d);
    out = onePoleLowpass (out, wetLp, wetCoeff);
}

/** Hz equivalent of legacy block-rate coeffs at 44.1 kHz (#218 baseline). */
float hzFromLegacyCoeff (float coeff, float refSampleRate) noexcept
{
    coeff = juce::jlimit (1.0e-6f, 0.999f, coeff);
    return -refSampleRate / juce::MathConstants<float>::twoPi * std::log (1.0f - coeff);
}

float coeffForHz (float hz, float sampleRate) noexcept
{
    hz = juce::jmax (1.0f, hz);
    return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / sampleRate);
}
} // namespace

void BbdChorus::prepare (double sampleRate) noexcept
{
    sampleRate_ = sampleRate;
    const float sr = static_cast<float> (sampleRate);
    constexpr float kReferenceSr = 44100.0f;
    constexpr float kLegacyWetCoeff = 0.14f;
    constexpr float kLegacyClockCoeff = 0.06f;
    const float wetHz = hzFromLegacyCoeff (kLegacyWetCoeff, kReferenceSr);
    const float clockHz = hzFromLegacyCoeff (kLegacyClockCoeff, kReferenceSr);
    wetLpCoeff_ = coeffForHz (wetHz, sr);
    /** Tap II wet Hz (mode 3 ship): tuned vs #218 for HF parity + ~2% less 2.5–5.5 kHz intermod @ 44.1 kHz. */
    wetLpCoeffTap2_ = coeffForHz (wetHz * 0.76f, sr);
    clockNoiseLpCoeff_ = coeffForHz (clockHz, sr);
    rng_.setSeed (0xBD13u);
    reset();
}

void BbdChorus::reset() noexcept
{
    chorusPhaseI_ = 0.0f;
    chorusPhaseII_ = 0.25f;
    delayWrite_ = 0;
    delayL_.fill (0.0f);
    delayR_.fill (0.0f);
    wetLpL_ = 0.0f;
    wetLpR_ = 0.0f;
    wetLpL2_ = 0.0f;
    wetLpR2_ = 0.0f;
    clockNoiseLp_ = 0.0f;
}

void BbdChorus::process (float& left, float& right, int mode) noexcept
{
    if (mode <= 0)
        return;

    const float rateI = 0.393f;
    const float rateII = 0.797f;

    chorusPhaseI_ += (mode >= 2 ? rateII : rateI) / static_cast<float> (sampleRate_);
    if (chorusPhaseI_ >= 1.0f)
        chorusPhaseI_ -= 1.0f;
    chorusPhaseII_ += rateII / static_cast<float> (sampleRate_);
    if (chorusPhaseII_ >= 1.0f)
        chorusPhaseII_ -= 1.0f;

    const float mod1 = triangle01 (chorusPhaseI_);
    const float mod2 = triangle01 (chorusPhaseII_);

    delayL_[static_cast<std::size_t> (delayWrite_)] = left;
    delayR_[static_cast<std::size_t> (delayWrite_)] = right;

    const bool legacy = measurementLegacy_;
    /** #218 baseline: fixed 0.14 wet / 0.06 clock at every sample rate. */
    const float wetCoeff = legacy ? 0.14f : wetLpCoeff_;
    const float clockCoeff = legacy ? 0.06f : clockNoiseLpCoeff_;
    constexpr float kClockGain = 0.00022f;

    float wL = 0.0f;
    float wR = 0.0f;
    if (mode == 3)
    {
        float aL = 0.0f;
        float aR = 0.0f;
        modulateDelay (delayL_, delayWrite_, 3.0f, 4.66f, mod1, sampleRate_, wetCoeff, wetLpL_, aL);
        modulateDelay (delayR_, delayWrite_, 3.0f, 4.66f, -mod1, sampleRate_, wetCoeff, wetLpR_, aR);
        float bL = 0.0f;
        float bR = 0.0f;
        if (legacy)
        {
            float tmpLpL = wetLpL_;
            float tmpLpR = wetLpR_;
            modulateDelay (delayL_, delayWrite_, 3.0f, 4.0f, mod2, sampleRate_, wetCoeff, tmpLpL, bL);
            modulateDelay (delayR_, delayWrite_, 3.0f, 4.0f, -mod2, sampleRate_, wetCoeff, tmpLpR, bR);
        }
        else
        {
            /* #218 copies post-tap-I wet state into tap II each sample (not persistent across samples). */
            wetLpL2_ = wetLpL_;
            wetLpR2_ = wetLpR_;
            modulateDelay (delayL_, delayWrite_, 3.0f, 4.0f, mod2, sampleRate_, wetLpCoeffTap2_, wetLpL2_, bL);
            modulateDelay (delayR_, delayWrite_, 3.0f, 4.0f, -mod2, sampleRate_, wetLpCoeffTap2_, wetLpR2_, bR);
        }
        wL = 0.5f * (aL + bL);
        wR = 0.5f * (aR + bR);
    }
    else
    {
        const float centerMs = 3.0f;
        const float swingMs = mode >= 2 ? 4.0f : 4.66f;
        modulateDelay (delayL_, delayWrite_, centerMs, swingMs, mod1, sampleRate_, wetCoeff, wetLpL_, wL);
        modulateDelay (delayR_, delayWrite_, centerMs, swingMs, -mod1, sampleRate_, wetCoeff, wetLpR_, wR);
    }

    delayWrite_ = (delayWrite_ + 1) % static_cast<int> (delayL_.size());

    const float clockNoise = rng_.nextFloat() * 2.0f - 1.0f;
    clockNoiseLp_ += clockCoeff * (clockNoise - clockNoiseLp_);
    wL += clockNoiseLp_ * kClockGain;
    wR += clockNoiseLp_ * kClockGain;

    constexpr float kDry = 0.863f;
    constexpr float kWet = 1.257f;
    const float norm = 1.0f / (kDry + kWet);
    left = norm * (kDry * left + kWet * wL);
    right = norm * (kDry * right + kWet * wR);
}
} // namespace junovax::dsp