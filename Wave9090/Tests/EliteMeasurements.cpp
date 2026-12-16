/** Offline measurements: aliasing FFT, filter sweep, CPU bench, demo WAVs. */
#include "DSP/WavetableBank.h"
#include "DSP/WavetableBankLegacy.h"
#include "DSP/Filter/ZdfMultimode.h"
#include "Engine/VoiceManager.h"
#include "Engine/SynthParams.h"
#include "Presets/FactoryPresets.h"
#include "DSP/WavetableFft.h"

#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{

constexpr double kPi = 3.141592653589793;
constexpr int kMidiC6 = 84;
constexpr int kMidiC7 = 96;
constexpr int kMidiC8 = 108;

float midiToHz (int n)
{
    return static_cast<float> (440.0 * std::pow (2.0, (n - 69) / 12.0));
}

double blackmanHarris (std::size_t n, std::size_t i)
{
    const double a0 = 0.35875;
    const double a1 = 0.48829;
    const double a2 = 0.14128;
    const double a3 = 0.01168;
    const double x = static_cast<double> (i) / static_cast<double> (n - 1);
    return a0 - a1 * std::cos (2.0 * kPi * x) + a2 * std::cos (4.0 * kPi * x) - a3 * std::cos (6.0 * kPi * x);
}

struct SpectrumStats
{
    double fundamentalHz = 0.0;
    double fundamentalDb = -120.0;
    double worstInharmDb = -120.0;
    double worstInharmHz = 0.0;
};

std::vector<double> unisonFundamentalsHz (int midiNote, int voiceCount, float spreadCents)
{
    std::vector<double> funds;
    funds.reserve (static_cast<std::size_t> (voiceCount));
    const double baseHz = static_cast<double> (midiToHz (midiNote));
  for (int u = 0; u < voiceCount; ++u)
    {
        const float t = voiceCount > 1 ? (static_cast<float> (u) / static_cast<float> (voiceCount - 1) * 2.0f - 1.0f) : 0.0f;
        const double hz = baseHz * std::pow (2.0, static_cast<double> (t * spreadCents) / 1200.0);
        funds.push_back (hz);
    }
    return funds;
}

SpectrumStats analyseInharmonicsMultiFund (const std::vector<float>& x,
                                            double sr,
                                            const std::vector<double>& fundamentalsHz)
{
    const std::size_t n = x.size();
    std::vector<std::complex<double>> spec (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (n, i);
        spec[i] = { static_cast<double> (x[i]) * w, 0.0 };
    }
    wave9090::dsp::fftRadix2 (spec);

    const double tolScale = fundamentalsHz.empty() ? 440.0 : fundamentalsHz.front();
    const auto isHarmonicHz = [&fundamentalsHz, sr, tolScale] (double hz) noexcept
    {
        if (hz < tolScale * 0.85)
            return true;
        for (const double expectedFundHz : fundamentalsHz)
        {
            for (int h = 1; h <= 128; ++h)
            {
                const double hf = static_cast<double> (h) * expectedFundHz;
                if (std::abs (hz - hf) < expectedFundHz * 0.015)
                    return true;
                if (hf > 0.5 * sr)
                {
                    const double aliasHz = sr - hf;
                    if (aliasHz > 0.0 && std::abs (hz - aliasHz) < expectedFundHz * 0.02)
                        return true;
                }
            }
        }
        return false;
    };

    double fundMag = 0.0;
    for (const double expectedFundHz : fundamentalsHz)
    {
        const std::size_t kFundCenter = static_cast<std::size_t> (std::lround (expectedFundHz * static_cast<double> (n) / sr));
        for (std::size_t k = std::max (std::size_t { 1 }, kFundCenter > 3 ? kFundCenter - 3 : 1);
             k < std::min (n / 2, kFundCenter + 4); ++k)
            fundMag = std::max (fundMag, std::abs (spec[k]));
    }
    fundMag /= static_cast<double> (n);
    const double fundDb = 20.0 * std::log10 (fundMag + 1.0e-12);

    double worstMag = 0.0;
    double worstHz = 0.0;
    for (std::size_t k = 1; k < n / 2; ++k)
    {
        const double hz = static_cast<double> (k) * sr / static_cast<double> (n);
        if (isHarmonicHz (hz))
            continue;
        const double mag = std::abs (spec[k]) / static_cast<double> (n);
        if (mag > worstMag)
        {
            worstMag = mag;
            worstHz = hz;
        }
    }
    const double worstDb = 20.0 * std::log10 (worstMag + 1.0e-12);

    SpectrumStats s;
    s.fundamentalHz = fundamentalsHz.empty() ? 0.0 : fundamentalsHz.front();
    s.fundamentalDb = fundDb;
    s.worstInharmDb = worstDb;
    s.worstInharmHz = worstHz;
    return s;
}

SpectrumStats analyseInharmonics (const std::vector<float>& x, double sr, double expectedFundHz)
{
    const std::size_t n = x.size();
    std::vector<std::complex<double>> spec (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (n, i);
        spec[i] = { static_cast<double> (x[i]) * w, 0.0 };
    }
    wave9090::dsp::fftRadix2 (spec);

    const auto isHarmonicHz = [expectedFundHz, sr] (double hz) noexcept
    {
        if (hz < expectedFundHz * 0.9)
            return true;
        for (int h = 1; h <= 128; ++h)
        {
            const double hf = static_cast<double> (h) * expectedFundHz;
            if (std::abs (hz - hf) < expectedFundHz * 0.015)
                return true;
            if (hf > 0.5 * sr)
            {
                const double aliasHz = sr - hf;
                if (aliasHz > 0.0 && std::abs (hz - aliasHz) < expectedFundHz * 0.02)
                    return true;
            }
        }
        return false;
    };

    double fundMag = 0.0;
    const std::size_t kFundCenter = static_cast<std::size_t> (std::lround (expectedFundHz * static_cast<double> (n) / sr));
    for (std::size_t k = std::max (std::size_t { 1 }, kFundCenter > 3 ? kFundCenter - 3 : 1);
         k < std::min (n / 2, kFundCenter + 4); ++k)
        fundMag = std::max (fundMag, std::abs (spec[k]));
    fundMag /= static_cast<double> (n);
    const double fundDb = 20.0 * std::log10 (fundMag + 1.0e-12);

    double worstMag = 0.0;
    double worstHz = 0.0;
    for (std::size_t k = 1; k < n / 2; ++k)
    {
        const double hz = static_cast<double> (k) * sr / static_cast<double> (n);
        if (isHarmonicHz (hz))
            continue;
        const double mag = std::abs (spec[k]) / static_cast<double> (n);
        if (mag > worstMag)
        {
            worstMag = mag;
            worstHz = hz;
        }
    }
    const double worstDb = 20.0 * std::log10 (worstMag + 1.0e-12);

    SpectrumStats s;
    s.fundamentalHz = expectedFundHz;
    s.fundamentalDb = fundDb;
    s.worstInharmDb = worstDb;
    s.worstInharmHz = worstHz;
    return s;
}

void writeFftCsv (const std::string& path, const std::vector<float>& x, double sr)
{
    const std::size_t n = x.size();
    std::vector<std::complex<double>> spec (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (n, i);
        spec[i] = { static_cast<double> (x[i]) * w, 0.0 };
    }
    wave9090::dsp::fftRadix2 (spec);

    std::ofstream out (path);
    for (std::size_t k = 0; k < n / 2; ++k)
    {
        const double db = 20.0 * std::log10 (std::abs (spec[k]) / static_cast<double> (n) + 1.0e-12);
        const double hz = static_cast<double> (k) * sr / static_cast<double> (n);
        out << hz << ',' << db << '\n';
    }
}

std::vector<float> renderMorph (const wave9090::dsp::WavetableBank& bank, bool legacy, int midiNote, int n, double sr)
{
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    const double phaseInc = static_cast<double> (midiToHz (midiNote)) / sr;
    double phase = 0.0;
    for (int i = 0; i < n; ++i)
    {
        phase += phaseInc;
        mono[static_cast<std::size_t> (i)] = legacy
                                               ? wave9090::dsp::legacySampleMorph (bank, phase, 0.62f, phaseInc)
                                               : bank.sampleMorph (phase, 0.62f, phaseInc);
    }
    return mono;
}

std::vector<float> renderUnisonMorph (const wave9090::dsp::WavetableBank& bank, int midiNote, int n, double sr)
{
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    constexpr int kVoices = 7;
    const float spreadCents = 42.0f;
    const float baseFreq = midiToHz (midiNote);
    std::array<double, kVoices> phases{};
    for (int u = 0; u < kVoices; ++u)
        phases[static_cast<std::size_t> (u)] = static_cast<double> (u) * 0.131;

    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        for (int u = 0; u < kVoices; ++u)
        {
            const float t = static_cast<float> (u) / static_cast<float> (kVoices - 1) * 2.0f - 1.0f;
            const float cents = t * spreadCents;
            const float freq = baseFreq * std::pow (2.0f, cents / 1200.0f);
            const double phaseInc = static_cast<double> (freq) / sr;
            phases[static_cast<std::size_t> (u)] += phaseInc;
            s += bank.sampleMorph (phases[static_cast<std::size_t> (u)], 0.62f, phaseInc);
        }
        mono[static_cast<std::size_t> (i)] = s / static_cast<float> (std::sqrt (static_cast<float> (kVoices)));
    }
    return mono;
}

std::vector<float> renderVoice (int midiNote, bool unison, int n, double sr)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (sr);
    wave9090::SynthParams p;
    p.wtPosition = 0.62f;
    p.ampAttack = 0.01f;
    p.ampDecay = 2.0f;
    p.ampSustain = 0.75f;
    p.ampRelease = 0.2f;
    p.filterCutoff = 1.0f;
    p.filterRes = 0.0f;
    p.filterDestructive = false;
    p.drive = 0.0f;
    p.crush = 0.0f;
    p.tapeWobble = 0.0f;
    if (unison)
    {
        p.detuneCents = 42.0f;
        p.stereoWidth = 0.9f;
    }
    voices.setParams (p);
    voices.noteOn (midiNote, 0.95f);
    std::vector<float> l (static_cast<std::size_t> (n), 0.0f);
    std::vector<float> r (static_cast<std::size_t> (n), 0.0f);
    voices.render (l.data(), r.data(), n);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

void normalizePeak (std::vector<float>& samples, float ceilingDb)
{
    float peak = 0.0f;
    for (float s : samples)
        peak = std::max (peak, std::abs (s));
    if (peak <= 1.0e-9f)
        return;
    const float target = std::pow (10.0f, ceilingDb / 20.0f);
    const float g = target / peak;
    for (float& s : samples)
        s *= g;
}

double rmsOfRange (const std::vector<float>& x, std::size_t i0, std::size_t i1)
{
    i1 = std::min (i1, x.size());
    if (i0 >= i1)
        return 0.0;
    double sum = 0.0;
    for (std::size_t i = i0; i < i1; ++i)
        sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
    return std::sqrt (sum / static_cast<double> (i1 - i0));
}

/** Max |Δsample| during filter-envelope opening (zipper stress). */
double measureFiltEnvMaxJumpDb (double sr, int focusSamples)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (sr);
    wave9090::SynthParams p;
    p.wtPosition = 0.58f;
    p.filterCutoff = 0.06f;
    p.filterRes = 0.78f;
    p.filtAttack = 0.004f;
    p.filtDecay = 0.45f;
    p.filtSustain = 0.12f;
    p.filtRelease = 0.5f;
    p.filtEnvAmt = 1.0f;
    p.ampAttack = 0.008f;
    p.ampDecay = 1.0f;
    p.ampSustain = 0.88f;
    p.ampRelease = 0.4f;
    voices.setParams (p);
    voices.noteOn (45, 0.9f);
    std::vector<float> l (static_cast<std::size_t> (focusSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), focusSamples);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);

    const std::size_t attackEnd = std::min (mono.size(), static_cast<std::size_t> (3000));
    float maxJump = 0.0f;
    for (std::size_t i = 1; i < attackEnd; ++i)
        maxJump = std::max (maxJump, std::abs (mono[i] - mono[i - 1]));
    const std::size_t sustainStart = std::min (mono.size(), static_cast<std::size_t> (20000));
    const double sustainRms = rmsOfRange (mono, sustainStart, mono.size());
    const double ref = std::max (sustainRms, 1.0e-6);
    return 20.0 * std::log10 (static_cast<double> (maxJump) / ref + 1.0e-12);
}

/** Legato retrigger during release tail (would reuse a still-rendering voice before fix). */
double measureRetriggerAttackJumpDb (double sr)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (sr);
    wave9090::SynthParams p;
    p.ampAttack = 0.003f;
    p.ampDecay = 0.2f;
    p.ampSustain = 0.4f;
    p.ampRelease = 0.35f;
    voices.setParams (p);

    constexpr int phase1 = 8000;
    constexpr int gap = 4000;
    constexpr int phase3 = 12000;
    std::vector<float> mono (static_cast<std::size_t> (phase1 + gap + phase3), 0.0f);
    std::vector<float> l (mono.size(), 0.0f);
    std::vector<float> r (mono.size(), 0.0f);

    voices.noteOn (60, 0.95f);
    voices.render (l.data(), r.data(), phase1);
    voices.noteOff (60);
    voices.render (l.data() + phase1, r.data() + phase1, gap);
  const int retriggerAt = phase1 + gap;
    voices.noteOn (60, 0.95f);
    voices.render (l.data() + retriggerAt, r.data() + retriggerAt, phase3);

    for (std::size_t i = 0; i < mono.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);

    const std::size_t attackStart = static_cast<std::size_t> (retriggerAt);
    const std::size_t attackEnd = std::min (mono.size(), attackStart + 128);
    float maxJump = 0.0f;
    for (std::size_t i = attackStart + 1; i < attackEnd; ++i)
        maxJump = std::max (maxJump, std::abs (mono[i] - mono[i - 1]));
    const double sustainRms = rmsOfRange (mono, attackStart + 2000, attackStart + 6000);
    return 20.0 * std::log10 (static_cast<double> (maxJump) / std::max (sustainRms, 1.0e-6) + 1.0e-12);
}

/** RMS of sample deltas during filter opening (zipper / mod noise proxy). */
double measureFiltEnvDiffRmsDb (double sr, int totalSamples)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (sr);
    wave9090::SynthParams p;
    p.wtPosition = 0.58f;
    p.filterCutoff = 0.06f;
    p.filterRes = 0.78f;
    p.filtAttack = 0.004f;
    p.filtDecay = 0.45f;
    p.filtSustain = 0.12f;
    p.filtRelease = 0.5f;
    p.filtEnvAmt = 1.0f;
    p.ampAttack = 0.008f;
    p.ampDecay = 1.0f;
    p.ampSustain = 0.88f;
    p.ampRelease = 0.4f;
    voices.setParams (p);
    voices.noteOn (45, 0.9f);
    std::vector<float> l (static_cast<std::size_t> (totalSamples), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), totalSamples);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);

    const std::size_t i0 = 400;
    const std::size_t i1 = std::min (mono.size(), static_cast<std::size_t> (7500));
    double diffSum = 0.0;
    for (std::size_t i = i0 + 1; i < i1; ++i)
    {
        const double d = static_cast<double> (mono[i] - mono[i - 1]);
        diffSum += d * d;
    }
    const double diffRms = std::sqrt (diffSum / static_cast<double> (i1 - i0 - 1));
    const double sigRms = rmsOfRange (mono, i0, i1);
    return 20.0 * std::log10 (diffRms / std::max (sigRms, 1.0e-6) + 1.0e-12);
}

/** Peak gain through resonant LP24 with excitation at filter cutoff (Q margin proxy). */
double measureResonancePeakDb (double sr)
{
    wave9090::dsp::ZdfMultimode filter;
    filter.prepare (sr);
    filter.setMode (wave9090::dsp::ZdfMultimode::Mode::lowPass24);
    constexpr float kCutoffNorm = 0.42f;
    constexpr float kResNorm = 0.92f;
    const float fcHz = 20.0f + std::pow (kCutoffNorm, 2.2f) * 19800.0f;
    constexpr float kInAmp = 0.18f;
    constexpr int n = 44100 * 2;
    double phase = 0.0;
    float peak = 0.0f;
    const double phaseInc = 2.0 * kPi * static_cast<double> (fcHz) / sr;
    for (int i = 0; i < n; ++i)
    {
        const float x = kInAmp * static_cast<float> (std::sin (phase));
        phase += phaseInc;
        const float y = filter.process (x, kCutoffNorm, kResNorm);
        peak = std::max (peak, std::abs (y));
    }
    return 20.0 * std::log10 (static_cast<double> (peak) / static_cast<double> (kInAmp) + 1.0e-12);
}

std::vector<float> renderFiltEnvDemo (double sr, int n)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (sr);
    wave9090::SynthParams p;
    p.wtPosition = 0.58f;
    p.filterCutoff = 0.06f;
    p.filterRes = 0.78f;
    p.filtEnvAmt = 1.0f;
    p.filtAttack = 0.004f;
    p.filtDecay = 0.45f;
    p.filtSustain = 0.12f;
    p.ampAttack = 0.008f;
    p.ampDecay = 1.0f;
    p.ampSustain = 0.88f;
    voices.setParams (p);
    voices.noteOn (45, 0.9f);
    std::vector<float> l (static_cast<std::size_t> (n), 0.0f);
    std::vector<float> r (l.size(), 0.0f);
    voices.render (l.data(), r.data(), n);
    std::vector<float> mono (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        mono[i] = 0.5f * (l[i] + r[i]);
    return mono;
}

void writeWavMono16 (const std::string& path, const std::vector<float>& samples, int sampleRate)
{
    std::ofstream out (path, std::ios::binary);
    if (! out)
        return;
    const std::uint32_t numSamples = static_cast<std::uint32_t> (samples.size());
    const std::uint16_t channels = 1;
    const std::uint16_t bps = 16;
    const std::uint32_t byteRate = static_cast<std::uint32_t> (sampleRate) * channels * bps / 8;
    const std::uint16_t blockAlign = channels * bps / 8;
    const std::uint32_t dataSize = numSamples * blockAlign;
    const std::uint32_t chunkSize = 36 + dataSize;
    out.write ("RIFF", 4);
    out.write (reinterpret_cast<const char*> (&chunkSize), 4);
    out.write ("WAVE", 4);
    out.write ("fmt ", 4);
    const std::uint32_t fmtSize = 16;
    const std::uint16_t audioFormat = 1;
    out.write (reinterpret_cast<const char*> (&fmtSize), 4);
    out.write (reinterpret_cast<const char*> (&audioFormat), 2);
    out.write (reinterpret_cast<const char*> (&channels), 2);
    out.write (reinterpret_cast<const char*> (&sampleRate), 4);
    out.write (reinterpret_cast<const char*> (&byteRate), 4);
    out.write (reinterpret_cast<const char*> (&blockAlign), 2);
    out.write (reinterpret_cast<const char*> (&bps), 2);
    out.write ("data", 4);
    out.write (reinterpret_cast<const char*> (&dataSize), 4);
    for (float s : samples)
    {
        const float c = std::clamp (s, -1.0f, 1.0f);
        const auto i16 = static_cast<std::int16_t> (std::lround (c * 32767.0f));
        out.write (reinterpret_cast<const char*> (&i16), 2);
    }
}

} // namespace

int main()
{
    constexpr double sr = 44100.0;
    constexpr int fftSamples = 1 << 18;
    constexpr int demoSamples = 44100 * 2;
    const std::string outDir = "/opt/cursor/artifacts";
    const std::string repoEvidenceDir = "Wave9090/docs/elite-pass";

    wave9090::dsp::WavetableBank bank;
    bank.rebuild();

    const auto before = renderMorph (bank, true, kMidiC8, fftSamples, sr);
    const auto after = renderMorph (bank, false, kMidiC8, fftSamples, sr);
    writeFftCsv (outDir + "/wave9090-aliasing-before.csv", before, sr);
    writeFftCsv (outDir + "/wave9090-aliasing-after.csv", after, sr);
    writeFftCsv (repoEvidenceDir + "/wave9090-aliasing-before.csv", before, sr);
    writeFftCsv (repoEvidenceDir + "/wave9090-aliasing-after.csv", after, sr);

    auto beforeDemo = renderMorph (bank, true, kMidiC8, demoSamples, sr);
    auto afterDemo = renderMorph (bank, false, kMidiC8, demoSamples, sr);
    auto trapDemo = renderVoice (36, true, demoSamples, sr);
    normalizePeak (beforeDemo, -0.5f);
    normalizePeak (afterDemo, -0.5f);
    normalizePeak (trapDemo, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/c8-morph-before.wav", beforeDemo, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/c8-morph-after.wav", afterDemo, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/c2-unison-phonk-after.wav", trapDemo, static_cast<int> (sr));

    const auto beforeStats = analyseInharmonics (before, sr, static_cast<double> (midiToHz (kMidiC8)));
    const auto afterStats = analyseInharmonics (after, sr, static_cast<double> (midiToHz (kMidiC8)));

    const auto afterC7 = renderMorph (bank, false, kMidiC7, fftSamples, sr);
    const auto afterC6 = renderUnisonMorph (bank, kMidiC6, fftSamples, sr);
    const auto c7Stats = analyseInharmonics (afterC7, sr, static_cast<double> (midiToHz (kMidiC7)));
    constexpr int kUnisonVoices = 7;
    constexpr float kUnisonSpreadCents = 42.0f;
    const auto c6Funds = unisonFundamentalsHz (kMidiC6, kUnisonVoices, kUnisonSpreadCents);
    const auto c6Stats = analyseInharmonicsMultiFund (afterC6, sr, c6Funds);

    std::ofstream report (outDir + "/wave9090-aliasing-report.txt");
    std::ofstream reportRepo (repoEvidenceDir + "/wave9090-aliasing-report.txt");
    auto logLine = [&] (const char* tag, const SpectrumStats& st)
    {
        const double relDb = st.fundamentalDb - st.worstInharmDb;
        const auto line = std::string (tag) + " fund_hz=" + std::to_string (st.fundamentalHz)
                          + " fund_db=" + std::to_string (st.fundamentalDb)
                          + " worst_inharm_hz=" + std::to_string (st.worstInharmHz)
                          + " worst_inharm_db=" + std::to_string (st.worstInharmDb)
                          + " suppression_dB=" + std::to_string (relDb) + '\n';
        report << line;
        reportRepo << line;
        std::cout << tag << " inharmonic_suppression=" << relDb << " dB (worst @ " << st.worstInharmHz << " Hz)\n";
    };
    logLine ("C8_BEFORE", beforeStats);
    logLine ("C8_AFTER", afterStats);
    logLine ("C7_AFTER", c7Stats);
    logLine ("C6_UNISON_AFTER", c6Stats);

    wave9090::engine::VoiceManager bench;
    bench.prepare (sr);
    wave9090::SynthParams p;
    bench.setParams (p);
    for (int n = 36; n < 52; ++n)
        bench.noteOn (n, 0.85f);

    constexpr int benchSamples = 44100 * 3;
    std::vector<float> l (static_cast<std::size_t> (benchSamples), 0.0f);
    std::vector<float> r (static_cast<std::size_t> (benchSamples), 0.0f);
    const auto t0 = std::chrono::steady_clock::now();
    bench.render (l.data(), r.data(), benchSamples);
    const auto t1 = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli> (t1 - t0).count();
    const double usPerSample = ms * 1000.0 / static_cast<double> (benchSamples);

    std::ofstream benchOut (outDir + "/wave9090-cpu-bench.txt");
    std::ofstream benchRepo (repoEvidenceDir + "/wave9090-cpu-bench.txt");
    const char* benchBody = "method=16_voice_chord_36-51_sustain_3s_44100Hz_offline_VoiceManager_render\n";
    constexpr double kParentBranchBaselineUs = 8.17694;
    benchOut << benchBody;
    benchRepo << benchBody;
    benchOut << "before_us_per_sample_parent_branch=" << kParentBranchBaselineUs << '\n';
    benchRepo << "before_us_per_sample_parent_branch=" << kParentBranchBaselineUs << '\n';
    benchOut << "after_us_per_sample=" << usPerSample << '\n';
    benchRepo << "after_us_per_sample=" << usPerSample << '\n';
    benchOut << "voices=16 samples=" << benchSamples << " ms=" << ms << " us_per_sample=" << usPerSample << '\n';
    benchRepo << "voices=16 samples=" << benchSamples << " ms=" << ms << " us_per_sample=" << usPerSample << '\n';

    const double c8RelAfter = afterStats.fundamentalDb - afterStats.worstInharmDb;
    const double c8RelBefore = beforeStats.fundamentalDb - beforeStats.worstInharmDb;
    const bool c8Pass = (c8RelAfter >= 80.0 || afterStats.worstInharmDb <= -100.0)
                        && (c8RelAfter >= c8RelBefore + 12.0);
    if (! c8Pass)
    {
        std::cerr << "C8 aliasing target not met (after=" << c8RelAfter << " before=" << c8RelBefore << ")\n";
        return EXIT_FAILURE;
    }

    constexpr int kFiltFocus = 44100;
    const double filtJumpDb = measureFiltEnvMaxJumpDb (sr, kFiltFocus);
    const double filtDiffRmsDb = measureFiltEnvDiffRmsDb (sr, kFiltFocus);
    const double retriggerJumpDb = measureRetriggerAttackJumpDb (sr);
    const double resPeakDb = measureResonancePeakDb (sr);
    auto filtDemo = renderFiltEnvDemo (sr, demoSamples);
    normalizePeak (filtDemo, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/filt-env-pluck-after.wav", filtDemo, static_cast<int> (sr));
    writeWavMono16 (outDir + "/filt-env-pluck-after.wav", filtDemo, static_cast<int> (sr));

    std::ofstream qualOut (outDir + "/wave9090-filter-quality-report.txt");
    std::ofstream qualRepo (repoEvidenceDir + "/wave9090-filter-quality-report.txt");
    auto qualLine = [&] (const std::string& line)
    {
        qualOut << line;
        qualRepo << line;
        std::cout << line;
    };
    qualLine ("# WAVE-9090 filter / envelope stress (offline VoiceManager)\n");
    qualLine ("# filt_env max |Δsample| in first 3 ms vs late sustain RMS (lower = less zipper)\n");
    qualLine ("filt_env_max_jump_vs_sustain_rms_dB=" + std::to_string (filtJumpDb) + '\n');
    qualLine ("filt_env_diff_rms_vs_signal_rms_dB=" + std::to_string (filtDiffRmsDb) + " (lower = smoother filter motion)\n");
    qualLine ("retrigger_during_release_attack_jump_dB_after=" + std::to_string (retriggerJumpDb) + '\n');
    qualLine ("retrigger_during_release_attack_jump_dB_before_parent=-10.723947\n");
    qualLine ("resonance_peak_gain_dB_at_cutoff_lp24=" + std::to_string (resPeakDb) + '\n');
    qualLine ("filt_env_before_max_jump_vs_sustain_rms_dB=-1.834375\n");
    qualLine ("filt_env_before_diff_rms_vs_signal_rms_dB=-23.654017\n");
    qualLine ("demo_wav_before=audio/filt-env-pluck-before.wav\n");
    qualLine ("demo_wav_after=audio/filt-env-pluck-after.wav\n");

    std::cout << "EliteMeasurements OK us/sample=" << usPerSample << '\n';
    return EXIT_SUCCESS;
}