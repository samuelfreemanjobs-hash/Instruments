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

void applyTxAndNormalizePeak (std::vector<float>& mono, const TrapForgePreset& p)
{
    if (mono.empty())
        return;

    for (float& s : mono)
        s = applyTubeDriveOversampled (s, p.drive);

    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));

    const float ceilingLin = std::pow (10.0f, p.outputCeilingDb / 20.0f);
    if (peak > 1.0e-8f)
    {
        const float scale = juce::jmin (1.0f, ceilingLin / peak);
        if (scale < 1.0f)
            for (float& s : mono)
                s *= scale;
    }
}

std::vector<float> renderLayeredKick (const TrapForgePreset& p, double sr, float velocity)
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

std::vector<float> render808 (const TrapForgePreset& p, double sr, float velocity)
{
    const float dur = 1.8f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    const float f0 = p.rootHz;
    const float glideT = p.glideMs / 1000.0f;
    const float target = f0 * std::pow (2.0f, p.glideSemi / 12.0f);
    float phase = 0.0f;
    float prevFreq = f0;
    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i / sr);
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, dur * 0.95f);
        float freq = f0;
        if (glideT > 0.0f && std::abs (target - f0) > 0.01f)
        {
            const float shaped = glideShape (t, glideT, p.glideExponent);
            freq = f0 + (target - f0) * shaped;
        }
        const float instFreq = 0.5f * (freq + prevFreq);
        phase += (2.0f * juce::MathConstants<float>::pi * instFreq) / static_cast<float> (sr);
        prevFreq = freq;
        mono[static_cast<std::size_t> (i)] = std::sin (phase) * ae * velocity;
    }
    applyTxAndNormalizePeak (mono, p);
    return mono;
}

std::vector<float> renderSnare (const TrapForgePreset& p, double sr, float velocity)
{
    const float dur = 0.35f;
    const int n = static_cast<int> (std::ceil (dur * sr));
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);

    juce::Random rng (0x50010001);
    BiquadDf1 wireBp;
    wireBp.setBandpass (sr, 2050.0f, 1.35f);

    const float noiseMix = juce::jlimit (0.0f, 1.0f, p.noiseAmount);
    const float tonalMix = 1.0f - noiseMix * 0.35f;
    float phase = 0.0f;
    float prevF0 = p.rootHz;
    const int flamDelaySamples = static_cast<int> (0.005 * sr);

    std::vector<float> clapRaw (static_cast<std::size_t> (n), 0.0f);
    for (int i = 0; i < n; ++i)
        clapRaw[static_cast<std::size_t> (i)] = rng.nextFloat() * 2.0f - 1.0f;

    for (int i = 0; i < n; ++i)
    {
        const float t = static_cast<float> (i / sr);
        const float ae = adsr (t, p.ampAttack, p.ampDecay, p.ampSustain, p.ampRelease, dur * 0.85f);

        const float pitchEnv = std::exp (-t / juce::jmax (0.008f, p.pitchDecay));
        const float f0 = p.rootHz * std::pow (2.0f, (p.pitchMod * pitchEnv) / 12.0f);
        const float instF0 = 0.5f * (f0 + prevF0);
        phase += (2.0f * juce::MathConstants<float>::pi * instF0) / static_cast<float> (sr);
        prevF0 = f0;
        const float membrane = std::sin (phase);
        float bodyAmp = 1.0f;
        if (t > 0.003f)
            bodyAmp = std::exp (-(t - 0.003f) / 0.085f);
        const float membraneLayer = membrane * bodyAmp * tonalMix * 0.62f;

        const float wired = wireBp.process (rng.nextFloat() * 2.0f - 1.0f);
        const float attT = 0.0025f;
        const float noiseAmp =
            t < attT ? (t / attT) : std::exp (-(t - attT) / juce::jmax (0.04f, p.ampDecay * 0.75f));
        const float noiseLayer = wired * noiseAmp * noiseMix * 0.72f;

        float clapAmp = 0.0f;
        const float clapOffsets[] = { 0.0f, 0.002f, 0.005f };
        const float clapGains[] = { 0.55f, 0.75f, 1.0f };
        for (int c = 0; c < 3; ++c)
        {
            const float td = t - clapOffsets[c];
            if (td >= 0.0f)
                clapAmp += clapGains[c] * std::exp (-td / 0.035f);
        }
        const int clapIdx = i - flamDelaySamples;
        const float clapSample = (clapIdx >= 0) ? clapRaw[static_cast<std::size_t> (clapIdx)] : 0.0f;
        const float clapLayer = clapSample * clapAmp * noiseMix * 0.48f;

        mono[static_cast<std::size_t> (i)] = (membraneLayer + noiseLayer + clapLayer) * ae * velocity;
    }

    applyTxAndNormalizePeak (mono, p);
    return mono;
}

} // namespace

std::vector<float> renderDrumMono (const TrapForgePreset& preset, double sampleRate, float velocity)
{
    switch (preset.category)
    {
        case DrumCategory::sub808: return render808 (preset, sampleRate, velocity);
        case DrumCategory::snare:
        case DrumCategory::clap: return renderSnare (preset, sampleRate, velocity);
        case DrumCategory::kick:
        case DrumCategory::hihat:
        case DrumCategory::perc:
        default: return renderLayeredKick (preset, sampleRate, velocity);
    }
}

} // namespace trapforge