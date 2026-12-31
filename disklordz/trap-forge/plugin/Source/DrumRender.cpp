#include "DrumRender.h"

#include <cmath>

namespace trapforge
{
namespace
{

float adsr (float t, float a, float d, float s, float r, float gate)
{
    if (t < a) return a > 0.0f ? t / a : 1.0f;
    if (t < a + d) return 1.0f - (1.0f - s) * ((t - a) / d);
    if (t < gate) return s;
    if (t < gate + r) return r > 0.0f ? s * (1.0f - (t - gate) / r) : 0.0f;
    return 0.0f;
}

float smoothstep01 (float u)
{
    const float x = juce::jlimit (0.0f, 1.0f, u);
    return x * x * (3.0f - 2.0f * x);
}

float glideShape (float t, float glideT, float glideExponent)
{
    if (glideT <= 0.0f)
        return 1.0f;
  const float u = juce::jlimit (0.0f, 1.0f, t / glideT);
    return std::pow (smoothstep01 (u), glideExponent);
}

struct BiquadDf1
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;

    void setBandpass (double sampleRate, float centerHz, float q)
    {
        const float w0 = 2.0f * juce::MathConstants<float>::pi * centerHz / static_cast<float> (sampleRate);
        const float alpha = std::sin (w0) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        b0 = alpha / a0;
        b1 = 0.0f;
        b2 = -alpha / a0;
        a1 = (-2.0f * std::cos (w0)) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    float process (float x0)
    {
        float y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        if (! std::isfinite (y0))
        {
            y0 = 0.0f;
            x1 = x2 = y1 = y2 = 0.0f;
        }
        else if (std::abs (y0) > 8.0f)
        {
            y0 = 8.0f * std::copysign (1.0f, y0);
            y1 = y2 = 0.0f;
        }
        x2 = x1;
        x1 = x0;
        y2 = y1;
        y1 = y0;
        return y0;
    }
};

float applyTubeDriveOversampled (float x, float driveNorm)
{
    const float gain = 1.0f + driveNorm * 4.5f;
    constexpr int os = 4;
    const float step = 1.0f / static_cast<float> (os);
    float accum = 0.0f;
    float denorm = 1.0f / (1.0f + driveNorm * 4.5f);
    for (int i = 0; i < os; ++i)
    {
        const float frac = (static_cast<float> (i) + 0.5f) * step;
        const float driven = std::tanh ((x * gain) * (0.85f + 0.3f * frac));
        accum += driven / denorm;
    }
    return accum / static_cast<float> (os);
}

float effectiveOutputCeilingDb (const TrapForgePreset& p)
{
    return juce::jmin (p.outputCeilingDb, -0.5f);
}

void normalizeToOutputCeiling (std::vector<float>& mono, const TrapForgePreset& p);

void applyTxAndNormalizePeak (std::vector<float>& mono, const TrapForgePreset& p)
{
    if (mono.empty())
        return;

    for (float& s : mono)
        s = applyTubeDriveOversampled (s, p.drive);

    normalizeToOutputCeiling (mono, p);
}

void applyTxInterpolatedOsInPlace (float* samples, int count, const TrapForgePreset& p, int osFactor, float prevIn)
{
    if (count <= 0 || osFactor < 1)
        return;

    const float driveNorm = p.drive;
    const float gain = 1.0f + driveNorm * 4.5f;
    const float denorm = 1.0f / (1.0f + driveNorm * 4.5f);
    const float invOs = 1.0f / static_cast<float> (osFactor);

    float prev = prevIn;
    for (int i = 0; i < count; ++i)
    {
        const float x1 = samples[i];
        float accum = 0.0f;
        for (int k = 0; k < osFactor; ++k)
        {
            const float t = (static_cast<float> (k) + 0.5f) * invOs;
            const float x = prev + t * (x1 - prev);
            accum += std::tanh (x * gain) / denorm;
        }
        samples[i] = accum * invOs;
        prev = x1;
    }
}

void applyTxAndNormalizePeakInterpolatedOs (std::vector<float>& mono, const TrapForgePreset& p, int osFactor)
{
    if (mono.empty() || osFactor < 1)
        return;

    applyTxInterpolatedOsInPlace (mono.data(), static_cast<int> (mono.size()), p, osFactor, 0.0f);
    normalizeToOutputCeiling (mono, p);
}

void normalizeToOutputCeiling (std::vector<float>& mono, const TrapForgePreset& p)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));

    const float ceilingLin = std::pow (10.0f, effectiveOutputCeilingDb (p) / 20.0f);
    if (peak > 1.0e-8f)
    {
        const float scale = juce::jmin (1.0f, ceilingLin / peak);
        for (float& s : mono)
            s *= scale;
    }
    for (float& s : mono)
        s = juce::jlimit (-ceilingLin, ceilingLin, s);
}

std::vector<float> legacyLayeredKick (const TrapForgePreset& p, double sr, float velocity)
{
    const float dur = juce::jmax (0.15f, p.ampDecay + p.ampRelease + 0.05f);
    const int n = static_cast<int> (std::ceil (dur * sr));
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    float phase = 0.0f;
    float prevF0 = p.rootHz;
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i / sr);
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, dur * 0.95f);
        const float beater =
            t < 0.006f ? std::exp (-t / 0.00075f) * std::sin (2.0f * juce::MathConstants<float>::pi * 3200.0f * t) * ae : 0.0f;
        const float pitchEnv = std::exp (-t / p.pitchDecay);
        const float f0 = p.rootHz * std::pow (2.0f, (p.pitchMod * pitchEnv) / 12.0f);
        const float instF0 = 0.5f * (f0 + prevF0);
        phase += (2.0f * juce::MathConstants<float>::pi * instF0) / static_cast<float> (sr);
        prevF0 = f0;
        const float body = std::sin (phase) * ae * 0.82f;
        const float sub = std::sin (phase * 0.5f) * ae * 0.45f;
        mono[static_cast<std::size_t> (i)] = (beater + body + sub) * velocity;
    }
    applyTxAndNormalizePeak (mono, p);
    return mono;
}

std::vector<float> renderLayeredKick (const TrapForgePreset& p, double sr, float velocity)
{
    constexpr int kOs = 4;
    const double srOs = sr * static_cast<double> (kOs);
    const float dur = juce::jmax (0.15f, p.ampDecay + p.ampRelease + 0.05f);
    const int n = static_cast<int> (std::ceil (dur * sr));
    const int nOs = n * kOs;
    std::vector<float> osMono (static_cast<std::size_t> (nOs), 0.0f);

    float phase = 0.0f;
    float prevF0 = p.rootHz;
    float beaterLp = 0.0f;
    const float beaterLpCoeff = std::exp (-2.0f * juce::MathConstants<float>::pi * 5200.0f / static_cast<float> (srOs));
    const float beaterLpMix = 1.0f - beaterLpCoeff;
    const float invSrOs = 1.0f / static_cast<float> (srOs);
    const float twoPiOverSrOs = (2.0f * juce::MathConstants<float>::pi) * invSrOs;
    const float beaterHz = 2650.0f;
    const float beaterLen = 0.0055f;

    for (int i = 0; i < nOs; ++i)
    {
        const float t = static_cast<float> (i) * invSrOs;
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, dur * 0.95f);
        float beater = 0.0f;
        if (t < beaterLen)
        {
            const float click =
                std::exp (-t / 0.00065f) * std::sin (2.0f * juce::MathConstants<float>::pi * beaterHz * t);
            beaterLp = beaterLpCoeff * beaterLp + beaterLpMix * click;
            beater = beaterLp * ae * 0.92f;
        }
        const float pitchEnv = std::exp (-t / p.pitchDecay);
        const float f0 = p.rootHz * std::exp2 ((p.pitchMod * pitchEnv) / 12.0f);
        const float instF0 = 0.5f * (f0 + prevF0);
        phase += twoPiOverSrOs * instF0;
        prevF0 = f0;
        const float body = std::sin (phase) * ae * 0.82f;
        const float sub = std::sin (phase * 0.5f) * ae * 0.45f;
        osMono[static_cast<std::size_t> (i)] = (beater + body + sub) * velocity;
    }

    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const std::size_t b = static_cast<std::size_t> (i * kOs);
        mono[static_cast<std::size_t> (i)] =
            0.25f * (osMono[b] + osMono[b + 1] + osMono[b + 2] + osMono[b + 3]);
    }

    applyTxAndNormalizePeakInterpolatedOs (mono, p, 4);
    return mono;
}

std::vector<float> legacyRender808 (const TrapForgePreset& p, double sr, float velocity)
{
    const float dur = 1.8f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    const float f0 = p.rootHz;
    const float glideT = p.glideMs / 1000.0f;
    const float target = f0 * std::pow (2.0f, p.glideSemi / 12.0f);
    float phase = 0.0f;
    float prevFreq = f0;
    const float invSr = 1.0f / static_cast<float> (sr);
    const float twoPiOverSr = (2.0f * juce::MathConstants<float>::pi) * invSr;
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i) * invSr;
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, dur * 0.95f);
        float freq = f0;
        if (glideT > 0.0f && std::abs (target - f0) > 0.01f)
        {
            const float shaped = glideShape (t, glideT, p.glideExponent);
            freq = f0 + (target - f0) * shaped;
        }
        const float instFreq = 0.5f * (freq + prevFreq);
        phase += twoPiOverSr * instFreq;
        prevFreq = freq;
        mono[static_cast<std::size_t> (i)] = std::sin (phase) * ae * velocity;
    }
    applyTxAndNormalizePeak (mono, p);
    return mono;
}

void render808FullOsInto (const TrapForgePreset& p,
                          double sr,
                          float velocity,
                          std::vector<float>& mono,
                          int driveOsFactor);

std::vector<float> render808Pass4ReferenceImpl (const TrapForgePreset& p, double sr, float velocity)
{
    std::vector<float> mono;
    render808FullOsInto (p, sr, velocity, mono, 4);
    return mono;
}

namespace detail
{
thread_local std::vector<float> g808OsScratch;
}

void render808FullOsInto (const TrapForgePreset& p,
                          double sr,
                          float velocity,
                          std::vector<float>& mono,
                          int driveOsFactor)
{
    constexpr int kOscOs = 4;
    const double srOs = sr * static_cast<double> (kOscOs);
    const float dur = 1.8f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    const int nOs = n * kOscOs;

    mono.resize (static_cast<std::size_t> (n));
    detail::g808OsScratch.resize (static_cast<std::size_t> (nOs));

    const float f0 = p.rootHz;
    const float glideT = p.glideMs / 1000.0f;
    const float target = f0 * std::exp2 (p.glideSemi / 12.0f);
    float phase = 0.0f;
    float prevFreq = f0;
    const float invSrOs = 1.0f / static_cast<float> (srOs);
    const float twoPiOverSrOs = (2.0f * juce::MathConstants<float>::pi) * invSrOs;
    const float gateT = dur * 0.95f;

    float* const osData = detail::g808OsScratch.data();
    for (int i = 0; i < nOs; ++i)
    {
        const float t = static_cast<float> (i) * invSrOs;
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, gateT);
        float freq = f0;
        if (glideT > 0.0f && std::abs (target - f0) > 0.01f)
        {
            const float shaped = glideShape (t, glideT, p.glideExponent);
            freq = f0 + (target - f0) * shaped;
        }
        const float instFreq = 0.5f * (freq + prevFreq);
        phase += twoPiOverSrOs * instFreq;
        prevFreq = freq;
        osData[i] = std::sin (phase) * ae * velocity;
    }

    float* const monoData = mono.data();
    for (int i = 0; i < n; ++i)
    {
        const int b = i * kOscOs;
        monoData[i] = 0.25f * (osData[b] + osData[b + 1] + osData[b + 2] + osData[b + 3]);
    }

    applyTxAndNormalizePeakInterpolatedOs (mono, p, driveOsFactor);
}

std::vector<float> render808Adaptive (const TrapForgePreset& p, double sr, float velocity)
{
    std::vector<float> mono;
    render808FullOsInto (p, sr, velocity, mono, 2);
    return mono;
}

std::vector<float> renderSnarePass5ReferenceImpl (const TrapForgePreset& p, double sr, float velocity)
{
    const float dur = 0.32f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);

    juce::Random rng (0x50010001);
    const float noiseMix = juce::jlimit (0.0f, 1.0f, p.noiseAmount);
    const float wireHz = 2000.0f + noiseMix * 450.0f;
    const float wireQ = 3.1f;

    BiquadDf1 wireBp;
    wireBp.setBandpass (sr, wireHz, wireQ);

    float hpState = 0.0f;
    const float hpCoeff = std::exp (-2.0f * juce::MathConstants<float>::pi * 7200.0f / static_cast<float> (sr));
    const float hpMix = 1.0f - hpCoeff;

    const float srF = static_cast<float> (sr);
    const float invSr = 1.0f / srF;
    const float twoPiOverSr = (2.0f * juce::MathConstants<float>::pi) * invSr;

    const float pitchDecaySec = juce::jmax (0.008f, p.pitchDecay);
    const float pitchDecayStep = std::exp (-invSr / pitchDecaySec);
    const float semitoneScale = p.pitchMod * (1.0f / 12.0f);

    const float snapDecay = juce::jmap (noiseMix, 0.0f, 1.0f, 0.038f, 0.022f);
    const float snapGain = 0.55f + noiseMix * 0.65f;
    const float snapDecayStep = std::exp (-invSr / snapDecay);
    const float flamDecayStep = std::exp (-invSr / (snapDecay * 0.85f));
    const float wireTailDecayStep = std::exp (-invSr / 0.052f);
    const float topDecayStep = std::exp (-invSr / 0.011f);
    const float bodyDecayStep = std::exp (-invSr / 0.085f);

    const int snapAttSamples = juce::jmax (1, static_cast<int> (std::lround (0.00055f * srF)));
    const int flamStartSample = static_cast<int> (std::lround (0.0018f * srF));
    const int bodyStartSample = static_cast<int> (std::lround (0.003f * srF));
    const int tailAttSamples = juce::jmax (1, static_cast<int> (std::lround (0.0016f * srF)));
    const float invSnapAtt = 1.0f / static_cast<float> (snapAttSamples);
    const float invTailAtt = 1.0f / static_cast<float> (tailAttSamples);

    const float bodyMixGain = 0.42f + (1.0f - noiseMix) * 0.22f;
    const float wireMixGain = 0.38f + noiseMix * 0.32f;
    const float airGain = noiseMix * 0.14f;

    float phase = 0.0f;
    float prevF0 = p.rootHz;
    float pitchEnv = 1.0f;
    float snapEnvPost = 1.0f;
    float flamEnv = 0.0f;
    float tailEnv = 0.0f;
    float topEnv = 1.0f;
    float bodyEnv = 1.0f;
    const float ampGateT = dur * 0.85f;

    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i) * invSr;
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, ampGateT);

        pitchEnv *= pitchDecayStep;
        const float f0 = p.rootHz * std::exp2 (semitoneScale * pitchEnv);
        const float instF0 = 0.5f * (f0 + prevF0);
        phase += twoPiOverSr * instF0;
        prevF0 = f0;
        const float membrane = std::sin (phase);
        if (i == bodyStartSample)
            bodyEnv = 1.0f;
        else if (i > bodyStartSample)
            bodyEnv *= bodyDecayStep;
        const float bodyLayer = membrane * bodyEnv * bodyMixGain;

        const float rawNoise = rng.nextFloat() * 2.0f - 1.0f;
        const float wired = wireBp.process (rawNoise);

        float snapEnv = 0.0f;
        if (i < snapAttSamples)
            snapEnv = static_cast<float> (i) * invSnapAtt;
        else
        {
            if (i == snapAttSamples)
                snapEnvPost = 1.0f;
            else
                snapEnvPost *= snapDecayStep;
            snapEnv = snapEnvPost;
        }
        if (i == flamStartSample)
            flamEnv = 1.0f;
        else if (i > flamStartSample)
            flamEnv *= flamDecayStep;
        const float snapLayer = wired * (snapEnv + 0.55f * flamEnv) * snapGain * noiseMix;

        if (i < tailAttSamples)
            tailEnv = static_cast<float> (i) * invTailAtt;
        else if (i == tailAttSamples)
            tailEnv = 1.0f;
        else
            tailEnv *= wireTailDecayStep;
        const float wireLayer = wired * tailEnv * wireMixGain;

        hpState = hpCoeff * hpState + hpMix * rawNoise;
        topEnv *= topDecayStep;
        const float air = (rawNoise - hpState) * topEnv * airGain;

        mono[static_cast<std::size_t> (i)] = (bodyLayer + snapLayer + wireLayer + air) * ae * velocity;
    }

    applyTxAndNormalizePeak (mono, p);
    return mono;
}

namespace detail
{
thread_local std::vector<float> gSnareOsScratch;
}

std::vector<float> renderSnare (const TrapForgePreset& p, double sr, float velocity)
{
    constexpr int kOs = 4;
    const double srOs = sr * static_cast<double> (kOs);
    const float dur = 0.32f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    const int nOs = n * kOs;

    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    detail::gSnareOsScratch.resize (static_cast<std::size_t> (nOs));
    float* const osData = detail::gSnareOsScratch.data();

    juce::Random rng (0x50010001);
    const float noiseMix = juce::jlimit (0.0f, 1.0f, p.noiseAmount);
    const float wireHz = 2000.0f + noiseMix * 450.0f;
    const float wireQ = 3.1f;

    BiquadDf1 wireBp;
    wireBp.setBandpass (srOs, wireHz, wireQ);

    float hpState = 0.0f;
    const float hpCoeff = std::exp (-2.0f * juce::MathConstants<float>::pi * 7200.0f / static_cast<float> (srOs));
    const float hpMix = 1.0f - hpCoeff;

    const float srF = static_cast<float> (srOs);
    const float invSr = 1.0f / srF;
    const float twoPiOverSr = (2.0f * juce::MathConstants<float>::pi) * invSr;

    const float pitchDecaySec = juce::jmax (0.008f, p.pitchDecay);
    const float pitchDecayStep = std::exp (-invSr / pitchDecaySec);
    const float semitoneScale = p.pitchMod * (1.0f / 12.0f);

    const float snapDecay = juce::jmap (noiseMix, 0.0f, 1.0f, 0.038f, 0.022f);
    const float snapGain = 0.55f + noiseMix * 0.65f;
    const float snapDecayStep = std::exp (-invSr / snapDecay);
    const float flamDecayStep = std::exp (-invSr / (snapDecay * 0.85f));
    const float wireTailDecayStep = std::exp (-invSr / 0.052f);
    const float topDecayStep = std::exp (-invSr / 0.011f);
    const float bodyDecayStep = std::exp (-invSr / 0.085f);

    const int snapAttSamples = juce::jmax (1, static_cast<int> (std::lround (0.00055f * srF)));
    const int flamStartSample = static_cast<int> (std::lround (0.0018f * srF));
    const int bodyStartSample = static_cast<int> (std::lround (0.003f * srF));
    const int tailAttSamples = juce::jmax (1, static_cast<int> (std::lround (0.0016f * srF)));
    const float invSnapAtt = 1.0f / static_cast<float> (snapAttSamples);
    const float invTailAtt = 1.0f / static_cast<float> (tailAttSamples);

    const float bodyMixGain = 0.42f + (1.0f - noiseMix) * 0.22f;
    const float wireMixGain = 0.38f + noiseMix * 0.32f;
    const float airGain = noiseMix * 0.14f;

    float phase = 0.0f;
    float prevF0 = p.rootHz;
    float pitchEnv = 1.0f;
    float snapEnvPost = 1.0f;
    float flamEnv = 0.0f;
    float tailEnv = 0.0f;
    float topEnv = 1.0f;
    float bodyEnv = 1.0f;
    const float ampGateT = dur * 0.85f;

    for (int i = 0; i < nOs; ++i)
    {
        const float t = static_cast<float> (i) * invSr;
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, ampGateT);

        pitchEnv *= pitchDecayStep;
        const float f0 = p.rootHz * std::exp2 (semitoneScale * pitchEnv);
        const float instF0 = 0.5f * (f0 + prevF0);
        phase += twoPiOverSr * instF0;
        prevF0 = f0;
        const float membrane = std::sin (phase);
        if (i == bodyStartSample)
            bodyEnv = 1.0f;
        else if (i > bodyStartSample)
            bodyEnv *= bodyDecayStep;
        const float bodyLayer = membrane * bodyEnv * bodyMixGain;

        const float rawNoise = rng.nextFloat() * 2.0f - 1.0f;
        const float wired = wireBp.process (rawNoise);

        float snapEnv = 0.0f;
        if (i < snapAttSamples)
            snapEnv = static_cast<float> (i) * invSnapAtt;
        else
        {
            if (i == snapAttSamples)
                snapEnvPost = 1.0f;
            else
                snapEnvPost *= snapDecayStep;
            snapEnv = snapEnvPost;
        }
        if (i == flamStartSample)
            flamEnv = 1.0f;
        else if (i > flamStartSample)
            flamEnv *= flamDecayStep;
        const float snapLayer = wired * (snapEnv + 0.55f * flamEnv) * snapGain * noiseMix;

        if (i < tailAttSamples)
            tailEnv = static_cast<float> (i) * invTailAtt;
        else if (i == tailAttSamples)
            tailEnv = 1.0f;
        else
            tailEnv *= wireTailDecayStep;
        const float wireLayer = wired * tailEnv * wireMixGain;

        hpState = hpCoeff * hpState + hpMix * rawNoise;
        topEnv *= topDecayStep;
        const float air = (rawNoise - hpState) * topEnv * airGain;

        osData[i] = (bodyLayer + snapLayer + wireLayer + air) * ae * velocity;
    }

    for (int i = 0; i < n; ++i)
    {
        const int b = i * kOs;
        mono[static_cast<std::size_t> (i)] =
            0.25f * (osData[b] + osData[b + 1] + osData[b + 2] + osData[b + 3]);
    }

    applyTxAndNormalizePeakInterpolatedOs (mono, p, 4);
    return mono;
}

} // namespace

std::vector<float> renderLayeredKickLegacy (const TrapForgePreset& p, double sr, float velocity)
{
    return legacyLayeredKick (p, sr, velocity);
}

std::vector<float> render808Legacy (const TrapForgePreset& p, double sr, float velocity)
{
    return legacyRender808 (p, sr, velocity);
}

std::vector<float> render808Pass4Reference (const TrapForgePreset& p, double sr, float velocity)
{
    return render808Pass4ReferenceImpl (p, sr, velocity);
}

std::vector<float> renderSnarePass5Reference (const TrapForgePreset& p, double sr, float velocity)
{
    return renderSnarePass5ReferenceImpl (p, sr, velocity);
}

std::vector<float> renderSnareLegacyFlatNoise (const TrapForgePreset& p, double sr, float velocity)
{
    const float dur = 0.32f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    juce::Random rng (0x50010001);
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i / sr);
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, dur * 0.85f);
        const float noise = (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-t / 0.045f);
        mono[static_cast<std::size_t> (i)] = noise * ae * velocity * 0.9f;
    }
    applyTxAndNormalizePeak (mono, p);
    return mono;
}

std::vector<float> renderDrumMono (const TrapForgePreset& preset, double sampleRate, float velocity)
{
    switch (preset.category)
    {
        case DrumCategory::sub808: return render808Adaptive (preset, sampleRate, velocity);
        case DrumCategory::snare:
        case DrumCategory::clap: return renderSnare (preset, sampleRate, velocity);
        case DrumCategory::kick:
        case DrumCategory::hihat:
        case DrumCategory::perc:
        default: return renderLayeredKick (preset, sampleRate, velocity);
    }
}

} // namespace trapforge