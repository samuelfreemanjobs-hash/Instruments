/** Offline measurements: aliasing FFT, filter sweep, CPU bench, demo WAVs. */
#include "DSP/WavetableBank.h"
#include "DSP/WavetableBankLegacy.h"
#include "DSP/Filter/ZdfMultimode.h"
#include "Engine/VoiceManager.h"
#include "Engine/SynthParams.h"
#include "Presets/FactoryPresets.h"
#include "DSP/WavetableFft.h"
#include "ElitePr192FiltEnvRender.h"
#include "ElitePhonk808Render.h"
#include "EliteTapeDriftRender.h"
#include "DSP/TapeWobbleLegacy.h"
#include "DSP/Effects/TapeWobble.h"
#include "DSP/DestructiveStagePr202.h"
#include "DSP/Oversampler2xPr202.h"
#include "DSP/Effects/DestructiveStage.h"
#include "DSP/Oversampler2x.h"
#include "DSP/ZdfMultimodePr192.h"
#include "DSP/ZdfMultimodePass5.h"
#include "EliteFilterResRender.h"
#include "EliteParamSmoothRender.h"

#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <fstream>
#include <algorithm>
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

/** Frozen from pass 5 commit `e7d93605` (stable single-run bench; do not overwrite in repo). */
constexpr double kPass5EngineBaselineUsPerSample = 7.40824;
/** Frozen pass 6 engine median (`Wave9090EliteMeasurements` on pass 6 branch). */
constexpr double kPass6EngineBaselineUsPerSample = 7.314494;
/** Frozen pass 7 engine median (`wave9090-pass7-cpu-bench.txt`). */
constexpr double kPass7EngineBaselineUsPerSample = 7.32724;
constexpr int kCpuBenchWarmupRuns = 20;
constexpr int kCpuBenchMeasureRuns = 51;

template <typename VoiceMgr>
double medianUsPerSampleBench (VoiceMgr& mgr, double sr, int benchSamples)
{
    mgr.prepare (sr);
    wave9090::SynthParams bp;
    mgr.setParams (bp);
    for (int n = 36; n < 52; ++n)
        mgr.noteOn (n, 0.85f);

    std::vector<float> ll (static_cast<std::size_t> (benchSamples), 0.0f);
    std::vector<float> rr (ll.size(), 0.0f);
    for (int w = 0; w < kCpuBenchWarmupRuns; ++w)
        mgr.render (ll.data(), rr.data(), benchSamples);

    std::vector<double> samples;
    samples.reserve (static_cast<std::size_t> (kCpuBenchMeasureRuns));
    for (int i = 0; i < kCpuBenchMeasureRuns; ++i)
    {
        const auto tA = std::chrono::steady_clock::now();
        mgr.render (ll.data(), rr.data(), benchSamples);
        const auto tB = std::chrono::steady_clock::now();
        samples.push_back (std::chrono::duration<double, std::milli> (tB - tA).count() * 1000.0
                           / static_cast<double> (benchSamples));
    }
    const auto mid = samples.begin() + static_cast<std::ptrdiff_t> (samples.size() / 2);
    std::nth_element (samples.begin(), mid, samples.end());
    return *mid;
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

struct AliasBandResult
{
    double peakVsFundDb = 0.0;
};

/** Peak non-harmonic magnitude vs fundamental in [loHz, hiHz] (destructive hash). */
AliasBandResult measureAliasPeakVsFundDb (const std::vector<float>& x,
                                          double sr,
                                          double expectedFundHz,
                                          double loHz,
                                          double hiHz)
{
    AliasBandResult out;
    const std::size_t n = x.size();
    if (n < 256)
        return out;

    std::vector<std::complex<double>> spec (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (n, i);
        spec[i] = { static_cast<double> (x[i]) * w, 0.0 };
    }
    wave9090::dsp::fftRadix2 (spec);

    const auto isHarmonicHz = [expectedFundHz, sr] (double hz) noexcept
    {
        if (hz < expectedFundHz * 0.85)
            return true;
        for (int h = 1; h <= 96; ++h)
        {
            const double hf = static_cast<double> (h) * expectedFundHz;
            if (std::abs (hz - hf) < expectedFundHz * 0.02)
                return true;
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

    double aliasMag = 0.0;
    const std::size_t kLo = static_cast<std::size_t> (loHz * static_cast<double> (n) / sr);
    const std::size_t kHi = static_cast<std::size_t> (hiHz * static_cast<double> (n) / sr);
    for (std::size_t k = kLo; k < std::min (n / 2, kHi); ++k)
    {
        const double hz = static_cast<double> (k) * sr / static_cast<double> (n);
        if (isHarmonicHz (hz))
            continue;
        aliasMag = std::max (aliasMag, std::abs (spec[k]) / static_cast<double> (n));
    }
    const double aliasDb = 20.0 * std::log10 (aliasMag + 1.0e-12);
    out.peakVsFundDb = aliasDb - fundDb;
    return out;
}

double measureHighBandAliasPeakDb (const std::vector<float>& x, double sr, double expectedFundHz)
{
    return measureAliasPeakVsFundDb (x, sr, expectedFundHz, 2500.0, 16000.0).peakVsFundDb;
}

void writeAliasResidualFftCsv (const std::string& path,
                               const std::vector<float>& x,
                               double sr,
                               double expectedFundHz)
{
    const std::size_t n = x.size();
    std::vector<std::complex<double>> spec (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (n, i);
        spec[i] = { static_cast<double> (x[i]) * w, 0.0 };
    }
    wave9090::dsp::fftRadix2 (spec);

    const auto isHarmonicHz = [expectedFundHz] (double hz) noexcept
    {
        if (hz < expectedFundHz * 0.85)
            return true;
        for (int h = 1; h <= 96; ++h)
        {
            const double hf = static_cast<double> (h) * expectedFundHz;
            if (std::abs (hz - hf) < expectedFundHz * 0.02)
                return true;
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

    std::ofstream out (path);
    for (std::size_t k = 0; k < n / 2; ++k)
    {
        const double hz = static_cast<double> (k) * sr / static_cast<double> (n);
        if (isHarmonicHz (hz))
            continue;
        const double binDb = 20.0 * std::log10 (std::abs (spec[k]) / static_cast<double> (n) + 1.0e-12);
        out << hz << ',' << (binDb - fundDb) << '\n';
    }
}

struct ResidualPoint
{
    double hz = 0.0;
    double dbVsFund = 0.0;
};

std::vector<ResidualPoint> computeAliasResidualSpectrum (const std::vector<float>& x,
                                                         double sr,
                                                         double expectedFundHz)
{
    const std::size_t n = x.size();
    std::vector<std::complex<double>> spec (n);
    for (std::size_t i = 0; i < n; ++i)
    {
        const double w = blackmanHarris (n, i);
        spec[i] = { static_cast<double> (x[i]) * w, 0.0 };
    }
    wave9090::dsp::fftRadix2 (spec);

    const auto isHarmonicHz = [expectedFundHz] (double hz) noexcept
    {
        if (hz < expectedFundHz * 0.85)
            return true;
        for (int h = 1; h <= 96; ++h)
        {
            const double hf = static_cast<double> (h) * expectedFundHz;
            if (std::abs (hz - hf) < expectedFundHz * 0.02)
                return true;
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

    std::vector<ResidualPoint> pts;
    pts.reserve (512);
    constexpr double kMinHz = 500.0;
    constexpr double kMaxHz = 18000.0;
    double nextEmitHz = kMinHz;
    for (std::size_t k = 0; k < n / 2; ++k)
    {
        const double hz = static_cast<double> (k) * sr / static_cast<double> (n);
        if (hz > kMaxHz)
            break;
        if (hz < kMinHz)
            continue;
        if (isHarmonicHz (hz))
            continue;
        if (hz + 1.0e-6 < nextEmitHz)
            continue;
        const double binDb = 20.0 * std::log10 (std::abs (spec[k]) / static_cast<double> (n) + 1.0e-12);
        pts.push_back ({ hz, binDb - fundDb });
        nextEmitHz += 90.0;
    }
    return pts;
}

void writeAliasResidualSpectrumJson (const std::string& path, const std::vector<ResidualPoint>& pts)
{
    std::ofstream out (path);
    out << "{\n  \"points\": [\n";
    for (std::size_t i = 0; i < pts.size(); ++i)
    {
        out << "    { \"hz\": " << pts[i].hz << ", \"db_vs_fund\": " << pts[i].dbVsFund << " }";
        out << (i + 1 < pts.size() ? ",\n" : "\n");
    }
    out << "  ]\n}\n";
}

void writeTrapHarshSpectrumBundleJson (const std::string& path,
                                       const std::vector<ResidualPoint>& beforePts,
                                       const std::vector<ResidualPoint>& afterPts,
                                       double hfPeakBeforeDb,
                                       double hfPeakAfterDb)
{
    std::ofstream out (path);
    out << "{\n";
    out << "  \"band_hz\": [8000, 18000],\n";
    out << "  \"hf_peak_vs_fund_dB_before\": " << hfPeakBeforeDb << ",\n";
    out << "  \"hf_peak_vs_fund_dB_after\": " << hfPeakAfterDb << ",\n";
    const auto writeSide = [&] (const char* key, const std::vector<ResidualPoint>& pts)
    {
        out << "  \"" << key << "\": [\n";
        for (std::size_t i = 0; i < pts.size(); ++i)
        {
            out << "    { \"hz\": " << pts[i].hz << ", \"db_vs_fund\": " << pts[i].dbVsFund << " }";
            out << (i + 1 < pts.size() ? ",\n" : "\n");
        }
        out << "  ]";
    };
    writeSide ("plot_before_pass5", beforePts);
    out << ",\n";
    writeSide ("plot_after_pass6", afterPts);
    out << "\n}\n";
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

struct FiltEnvOpeningMetrics
{
    double onsetMs = 30.0;
    double maxJumpVsSustainRmsDb = 0.0;
    double diffRmsVsSignalRmsDb = 0.0;
};

std::size_t msToSamples (double sr, double ms) noexcept
{
    return static_cast<std::size_t> (std::lround (sr * ms * 0.001));
}

FiltEnvOpeningMetrics analyseFiltEnvOpening (const std::vector<float>& mono, double sr)
{
    FiltEnvOpeningMetrics m;
    const std::size_t winEnd = std::min (mono.size(), msToSamples (sr, 30.0));
    if (winEnd < 2)
        return m;

    float peakWin = 0.0f;
    for (std::size_t i = 0; i < winEnd; ++i)
        peakWin = std::max (peakWin, std::abs (mono[i]));
    const float thr = std::max (peakWin * 0.05f, 1.0e-6f);
    for (std::size_t i = 0; i < winEnd; ++i)
    {
        if (std::abs (mono[i]) >= thr)
        {
            m.onsetMs = static_cast<double> (i) / sr * 1000.0;
            break;
        }
    }

    float maxJump = 0.0f;
    for (std::size_t i = 1; i < winEnd; ++i)
        maxJump = std::max (maxJump, std::abs (mono[i] - mono[i - 1]));

    const std::size_t sustainStart = std::min (mono.size(), msToSamples (sr, 200.0));
    const double sustainRms = std::max (rmsOfRange (mono, sustainStart, mono.size()), 1.0e-6);
    m.maxJumpVsSustainRmsDb = 20.0 * std::log10 (static_cast<double> (maxJump) / sustainRms + 1.0e-12);

    const std::size_t diffStart = std::min (std::size_t { 1 }, winEnd);
    double diffSum = 0.0;
    for (std::size_t i = diffStart + 1; i < winEnd; ++i)
    {
        const double d = static_cast<double> (mono[i] - mono[i - 1]);
        diffSum += d * d;
    }
    const double diffRms = std::sqrt (diffSum / static_cast<double> (winEnd - diffStart - 1));
    const double sigRms = std::max (rmsOfRange (mono, 0, winEnd), 1.0e-6);
    m.diffRmsVsSignalRmsDb = 20.0 * std::log10 (diffRms / sigRms + 1.0e-12);
    return m;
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

std::vector<float> renderFiltEnvDemo (double sr, int n)
{
    wave9090::engine::VoiceManager voices;
    voices.prepare (sr);
    const wave9090::SynthParams p = wave9090::test::makeFiltEnvPluckParams();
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

struct TapeDriftMetrics
{
    double pitchPpCents = 0.0;
    double pitchStdCents = 0.0;
};

template <typename TapeT>
TapeDriftMetrics measureTapePitchDrift (double sr, float macro, int numSamples)
{
    TapeT tape;
    tape.prepare (sr);
    tape.setMacro (macro);
    tape.seed (0x2a9f17c3u);

    double minC = 1.0e9;
    double maxC = -1.0e9;
    double sum = 0.0;
    double sumSq = 0.0;
    const int n = numSamples;
    for (int i = 0; i < n; ++i)
    {
        tape.tickSample();
        const float mul = std::max (tape.pitchMultiplier(), 1.0e-6f);
        const double cents = 1200.0 * std::log2 (static_cast<double> (mul));
        minC = std::min (minC, cents);
        maxC = std::max (maxC, cents);
        sum += cents;
        sumSq += cents * cents;
        tape.endSample();
    }
    TapeDriftMetrics m;
    const double mean = sum / static_cast<double> (n);
    const double var = std::max (0.0, sumSq / static_cast<double> (n) - mean * mean);
    m.pitchPpCents = maxC - minC;
    m.pitchStdCents = std::sqrt (var);
    return m;
}

template <typename TapeT>
void writeTapePitchTraceCsv (const std::string& path, double sr, float macro, int numSamples)
{
    TapeT tape;
    tape.prepare (sr);
    tape.setMacro (macro);
    tape.seed (0x2a9f17c3u);
    std::ofstream out (path);
    for (int i = 0; i < numSamples; ++i)
    {
        tape.tickSample();
        const float mul = std::max (tape.pitchMultiplier(), 1.0e-6f);
        const double tMs = static_cast<double> (i) / sr * 1000.0;
        const double cents = 1200.0 * std::log2 (static_cast<double> (mul));
        out << tMs << ',' << cents << '\n';
        tape.endSample();
    }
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

    std::ofstream benchOut (outDir + "/wave9090-cpu-bench-live.txt");
    const char* benchBody = "method=16_voice_chord_36-51_sustain_3s_44100Hz_offline_VoiceManager_render\n";
    constexpr double kPriorPassBaselineUs = 6.96308;
    benchOut << benchBody;
    benchOut << "before_us_per_sample_prior_pass4_commit=" << kPriorPassBaselineUs << '\n';
    benchOut << "after_us_per_sample_single_run=" << usPerSample << '\n';
    benchOut << "frozen_pass5_baseline_us_per_sample=" << kPass5EngineBaselineUsPerSample << '\n';
    benchOut << "voices=16 samples=" << benchSamples << " ms=" << ms << " us_per_sample=" << usPerSample << '\n';

    const double c8RelAfter = afterStats.fundamentalDb - afterStats.worstInharmDb;
    const double c8RelBefore = beforeStats.fundamentalDb - beforeStats.worstInharmDb;
    const bool c8Pass = (c8RelAfter >= 80.0 || afterStats.worstInharmDb <= -100.0)
                        && (c8RelAfter >= c8RelBefore + 12.0);
    if (! c8Pass)
    {
        std::cerr << "C8 aliasing target not met (after=" << c8RelAfter << " before=" << c8RelBefore << ")\n";
        return EXIT_FAILURE;
    }

    const auto filtPr192 = wave9090::test::renderFiltEnvPr192Mono (sr, demoSamples);
    auto filtAfter = renderFiltEnvDemo (sr, demoSamples);

    const auto pr192Metrics = analyseFiltEnvOpening (filtPr192, sr);
    const auto afterMetrics = analyseFiltEnvOpening (filtAfter, sr);
    const double retriggerJumpDb = measureRetriggerAttackJumpDb (sr);
    const double resPeakPr192 = static_cast<double> (wave9090::test::pr192::ZdfMultimode::resonancePeakGainDb (sr));
    const double resPeakAfter = static_cast<double> (wave9090::dsp::ZdfMultimode::measureResonancePeakGainDb (sr));

    auto filtBeforeWav = filtPr192;
    auto filtAfterWav = filtAfter;
    normalizePeak (filtBeforeWav, -0.5f);
    normalizePeak (filtAfterWav, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/filt-env-pluck-before.wav", filtBeforeWav, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/filt-env-pluck-after.wav", filtAfterWav, static_cast<int> (sr));
    writeWavMono16 (outDir + "/filt-env-pluck-before-raw.wav", filtPr192, static_cast<int> (sr));
    writeWavMono16 (outDir + "/filt-env-pluck-after-raw.wav", filtAfter, static_cast<int> (sr));

    std::ofstream qualOut (outDir + "/wave9090-filter-quality-report.txt");
    std::ofstream qualRepo (repoEvidenceDir + "/wave9090-filter-quality-report.txt");
    auto qualLine = [&] (const std::string& line)
    {
        qualOut << line;
        qualRepo << line;
        std::cout << line;
    };
    qualLine ("# WAVE-9090 filter-envelope pluck (PR #192 baseline vs current VoiceManager)\n");
    qualLine ("# Opening metrics use identical 0-30 ms window and sustain RMS reference (200 ms+)\n");
    qualLine ("pr192_onset_ms=" + std::to_string (pr192Metrics.onsetMs) + '\n');
    qualLine ("after_onset_ms=" + std::to_string (afterMetrics.onsetMs) + '\n');
    qualLine ("onset_delta_ms=" + std::to_string (afterMetrics.onsetMs - pr192Metrics.onsetMs) + '\n');
    qualLine ("pr192_max_jump_vs_sustain_rms_dB_0_30ms=" + std::to_string (pr192Metrics.maxJumpVsSustainRmsDb) + '\n');
    qualLine ("after_max_jump_vs_sustain_rms_dB_0_30ms=" + std::to_string (afterMetrics.maxJumpVsSustainRmsDb) + '\n');
    qualLine ("pr192_diff_rms_vs_signal_rms_dB_0_30ms=" + std::to_string (pr192Metrics.diffRmsVsSignalRmsDb) + '\n');
    qualLine ("after_diff_rms_vs_signal_rms_dB_0_30ms=" + std::to_string (afterMetrics.diffRmsVsSignalRmsDb) + '\n');
    qualLine ("retrigger_during_release_attack_jump_dB=" + std::to_string (retriggerJumpDb) + '\n');
    qualLine ("resonance_peak_gain_dB_pr192_filter=" + std::to_string (resPeakPr192) + '\n');
    qualLine ("resonance_peak_gain_dB_current_filter=" + std::to_string (resPeakAfter) + '\n');
    qualLine ("demo_wav_before=audio/filt-env-pluck-before.wav\n");
    qualLine ("demo_wav_after=audio/filt-env-pluck-after.wav\n");

    const bool onsetOk = std::abs (afterMetrics.onsetMs - pr192Metrics.onsetMs) <= 0.5;
    if (! onsetOk)
    {
        std::cerr << "Filter pluck onset delta " << (afterMetrics.onsetMs - pr192Metrics.onsetMs)
                  << " ms exceeds 0.5 ms vs PR #192 baseline\n";
        return EXIT_FAILURE;
    }

    constexpr int kPhonkSamples = 1 << 17;
    const auto phonkBefore = wave9090::test::renderPhonk808VoiceManager<wave9090::test::Pr202VoiceManager> (sr, kPhonkSamples);
    const auto phonkAfter = wave9090::test::renderPhonk808VoiceManager<wave9090::engine::VoiceManager> (sr, kPhonkSamples);


    const double phonkFundHz = static_cast<double> (midiToHz (36));
    const double phonkAliasBefore = measureHighBandAliasPeakDb (phonkBefore, sr, phonkFundHz);
    const double phonkAliasAfter = measureHighBandAliasPeakDb (phonkAfter, sr, phonkFundHz);
    const auto phonkMidBefore = measureAliasPeakVsFundDb (phonkBefore, sr, phonkFundHz, 2500.0, 6000.0);
    const auto phonkMidAfter = measureAliasPeakVsFundDb (phonkAfter, sr, phonkFundHz, 2500.0, 6000.0);
    const auto phonkHighBefore = measureAliasPeakVsFundDb (phonkBefore, sr, phonkFundHz, 6000.0, 18000.0);
    const auto phonkHighAfter = measureAliasPeakVsFundDb (phonkAfter, sr, phonkFundHz, 6000.0, 18000.0);

    writeAliasResidualFftCsv (outDir + "/wave9090-destruct-aliasing-before.csv", phonkBefore, sr, phonkFundHz);
    writeAliasResidualFftCsv (outDir + "/wave9090-destruct-aliasing-after.csv", phonkAfter, sr, phonkFundHz);

    auto phonkBeforeWav = phonkBefore;
    auto phonkAfterWav = phonkAfter;
    normalizePeak (phonkBeforeWav, -0.5f);
    normalizePeak (phonkAfterWav, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/phonk-808-destruct-before.wav", phonkBeforeWav, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/phonk-808-destruct-after.wav", phonkAfterWav, static_cast<int> (sr));
    writeWavMono16 (outDir + "/phonk-808-destruct-before.wav", phonkBeforeWav, static_cast<int> (sr));
    writeWavMono16 (outDir + "/phonk-808-destruct-after.wav", phonkAfterWav, static_cast<int> (sr));

    std::ofstream destructOut (outDir + "/wave9090-destruct-aliasing-report.txt");
    std::ofstream destructRepo (repoEvidenceDir + "/wave9090-destruct-aliasing-report.txt");
    auto destructLine = [&] (const std::string& line)
    {
        destructOut << line;
        destructRepo << line;
        std::cout << line;
    };
    destructLine ("# WAVE-9090 elite pass 4 — phonk 808 VoiceManager A/B (same chain; PR #202 destruct/OS vs pass 4)\n");
    destructLine ("# Peak non-harmonic vs fundamental (dB); negative delta = lower alias vs fund\n");
    destructLine ("PHONK_BEFORE hf_alias_peak_vs_fund_dB_2p5_16k=" + std::to_string (phonkAliasBefore) + '\n');
    destructLine ("PHONK_AFTER hf_alias_peak_vs_fund_dB_2p5_16k=" + std::to_string (phonkAliasAfter) + '\n');
    destructLine ("delta_hf_alias_dB_2p5_16k=" + std::to_string (phonkAliasAfter - phonkAliasBefore) + '\n');
    destructLine ("PHONK_BEFORE hf_alias_peak_vs_fund_dB_2p5_6k=" + std::to_string (phonkMidBefore.peakVsFundDb) + '\n');
    destructLine ("PHONK_AFTER hf_alias_peak_vs_fund_dB_2p5_6k=" + std::to_string (phonkMidAfter.peakVsFundDb) + '\n');
    destructLine ("PHONK_BEFORE hf_alias_peak_vs_fund_dB_6k_18k=" + std::to_string (phonkHighBefore.peakVsFundDb) + '\n');
    destructLine ("PHONK_AFTER hf_alias_peak_vs_fund_dB_6k_18k=" + std::to_string (phonkHighAfter.peakVsFundDb) + '\n');
    destructLine ("delta_hf_alias_dB_6k_18k=" + std::to_string (phonkHighAfter.peakVsFundDb - phonkHighBefore.peakVsFundDb) + '\n');
    destructLine ("spectrum_csv=non_harmonic_bins_vs_fund_dB (matches gate metric)\n");
    destructLine ("demo_wav_before=audio/phonk-808-destruct-before.wav\n");
    destructLine ("demo_wav_after=audio/phonk-808-destruct-after.wav\n");

    constexpr double kHighBandMaxRegressionDb = 0.5;
    constexpr double kMidBandMinImproveDb = 0.75;
    if (phonkAliasAfter > phonkAliasBefore - kMidBandMinImproveDb)
    {
        std::cerr << "Destructive phonk HF alias 2.5-16k target not met (delta=" << (phonkAliasAfter - phonkAliasBefore)
                  << " dB, need >=" << kMidBandMinImproveDb << " dB vs fund)\n";
        return EXIT_FAILURE;
    }
    if (phonkHighAfter.peakVsFundDb > phonkHighBefore.peakVsFundDb + kHighBandMaxRegressionDb)
    {
        std::cerr << "Destructive phonk 6-18k alias regressed (before=" << phonkHighBefore.peakVsFundDb
                  << " after=" << phonkHighAfter.peakVsFundDb << " dB vs fund)\n";
        return EXIT_FAILURE;
    }

    constexpr float kTapeMacroBench = 0.75f;
    constexpr int kTapeDriftSamples = static_cast<int> (sr * 10.0);
    const auto tapeBeforeMetrics = measureTapePitchDrift<wave9090::test::legacy::TapeWobble> (sr, kTapeMacroBench, kTapeDriftSamples);
    const auto tapeAfterMetrics = measureTapePitchDrift<wave9090::dsp::TapeWobble> (sr, kTapeMacroBench, kTapeDriftSamples);

    writeTapePitchTraceCsv<wave9090::test::legacy::TapeWobble> (outDir + "/wave9090-tape-drift-pitch-before.csv", sr, kTapeMacroBench, kTapeDriftSamples);
    writeTapePitchTraceCsv<wave9090::dsp::TapeWobble> (outDir + "/wave9090-tape-drift-pitch-after.csv", sr, kTapeMacroBench, kTapeDriftSamples);

    constexpr int kTapeRenderSamples = static_cast<int> (sr * 4.0);
    const auto tapeAudioBefore = wave9090::test::renderTapeDriftVoiceManager<wave9090::test::LegacyTapeVoiceManager> (sr, kTapeRenderSamples);
    const auto tapeAudioAfter = wave9090::test::renderTapeDriftVoiceManager<wave9090::engine::VoiceManager> (sr, kTapeRenderSamples);

    auto tapeWavBefore = tapeAudioBefore;
    auto tapeWavAfter = tapeAudioAfter;
    normalizePeak (tapeWavBefore, -0.5f);
    normalizePeak (tapeWavAfter, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/tape-drift-lofi-before.wav", tapeWavBefore, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/tape-drift-lofi-after.wav", tapeWavAfter, static_cast<int> (sr));
    writeWavMono16 (outDir + "/tape-drift-lofi-before.wav", tapeWavBefore, static_cast<int> (sr));
    writeWavMono16 (outDir + "/tape-drift-lofi-after.wav", tapeWavAfter, static_cast<int> (sr));
    constexpr std::size_t kTapeWaveFft = 1u << 17u;
    const auto tailSlice = [] (const std::vector<float>& x, std::size_t fftLen)
    {
        if (x.size() >= fftLen)
            return std::vector<float> (x.end() - static_cast<std::ptrdiff_t> (fftLen), x.end());
        return x;
    };
    writeFftCsv (outDir + "/wave9090-tape-drift-wave-before.csv", tailSlice (tapeWavBefore, kTapeWaveFft), sr);
    writeFftCsv (outDir + "/wave9090-tape-drift-wave-after.csv", tailSlice (tapeWavAfter, kTapeWaveFft), sr);

    std::ofstream driftOut (outDir + "/wave9090-tape-drift-report.txt");
    std::ofstream driftRepo (repoEvidenceDir + "/wave9090-tape-drift-report.txt");
    auto driftLine = [&] (const std::string& line)
    {
        driftOut << line;
        driftRepo << line;
        std::cout << line;
    };
    driftLine ("# WAVE-9090 elite pass 5 — analog tape drift (legacy dual-LFO vs wander + filter breathe)\n");
    driftLine ("macro=" + std::to_string (kTapeMacroBench) + " samples=" + std::to_string (kTapeDriftSamples) + '\n');
    driftLine ("BEFORE_pitch_pp_cents=" + std::to_string (tapeBeforeMetrics.pitchPpCents) + '\n');
    driftLine ("AFTER_pitch_pp_cents=" + std::to_string (tapeAfterMetrics.pitchPpCents) + '\n');
    driftLine ("delta_pitch_pp_cents=" + std::to_string (tapeAfterMetrics.pitchPpCents - tapeBeforeMetrics.pitchPpCents) + '\n');
    driftLine ("BEFORE_pitch_std_cents=" + std::to_string (tapeBeforeMetrics.pitchStdCents) + '\n');
    driftLine ("AFTER_pitch_std_cents=" + std::to_string (tapeAfterMetrics.pitchStdCents) + '\n');
    driftLine ("delta_pitch_std_cents=" + std::to_string (tapeAfterMetrics.pitchStdCents - tapeBeforeMetrics.pitchStdCents) + '\n');
    driftLine ("demo_wav_before=audio/tape-drift-lofi-before.wav\n");
    driftLine ("demo_wav_after=audio/tape-drift-lofi-after.wav\n");

    // Pass 5 metrics JSON in repo is frozen at commit e7d93605 — harness writes live tape stats to outDir only.
    std::ofstream metricsJson (outDir + "/wave9090-pass5-metrics-live.json");
    metricsJson << "{\n";
    metricsJson << "  \"pass\": 5,\n";
    metricsJson << "  \"focus\": \"analog_tape_drift\",\n";
    metricsJson << "  \"tape_macro\": " << kTapeMacroBench << ",\n";
    metricsJson << "  \"pitch_pp_cents_before\": " << tapeBeforeMetrics.pitchPpCents << ",\n";
    metricsJson << "  \"pitch_pp_cents_after\": " << tapeAfterMetrics.pitchPpCents << ",\n";
    metricsJson << "  \"pitch_std_cents_before\": " << tapeBeforeMetrics.pitchStdCents << ",\n";
    metricsJson << "  \"pitch_std_cents_after\": " << tapeAfterMetrics.pitchStdCents << ",\n";
    metricsJson << "  \"cpu_us_per_sample_before_pass4\": " << kPriorPassBaselineUs << ",\n";
    metricsJson << "  \"cpu_us_per_sample_after_pass5_single_run\": " << usPerSample << ",\n";
    metricsJson << "  \"frozen_pass5_baseline_us_per_sample\": " << kPass5EngineBaselineUsPerSample << '\n';
    metricsJson << "}\n";

    constexpr double kMinPitchPpGainCents = 4.0;
    constexpr double kMinStdGainCents = 0.75;
    if (tapeAfterMetrics.pitchPpCents < tapeBeforeMetrics.pitchPpCents + kMinPitchPpGainCents)
    {
        std::cerr << "Pass 5 tape pitch peak-to-peak gain not met\n";
        return EXIT_FAILURE;
    }
    if (tapeAfterMetrics.pitchStdCents < tapeBeforeMetrics.pitchStdCents + kMinStdGainCents)
    {
        std::cerr << "Pass 5 tape pitch std gain not met\n";
        return EXIT_FAILURE;
    }
    const double cpuDeltaPct = (usPerSample - kPriorPassBaselineUs) / kPriorPassBaselineUs * 100.0;
    benchOut << "pass5_single_run_cpu_delta_percent=" << cpuDeltaPct << '\n';

    const double srsPass6[] = { 44100.0, 48000.0, 96000.0 };
    double peakPass5[3] = {};
    double peakProd[3] = {};
    double idlePass5[3] = {};
    double idleProd[3] = {};
    for (int si = 0; si < 3; ++si)
    {
        peakPass5[si] = static_cast<double> (wave9090::test::pass5::ZdfMultimode::measureResonancePeakGainDb (srsPass6[si]));
        peakProd[si] = static_cast<double> (wave9090::dsp::ZdfMultimode::measureResonancePeakGainDb (srsPass6[si]));
        idlePass5[si] = static_cast<double> (wave9090::test::pass5::ZdfMultimode::measureSelfOscIdlePeakDb (srsPass6[si]));
        idleProd[si] = static_cast<double> (wave9090::dsp::ZdfMultimode::measureSelfOscIdlePeakDb (srsPass6[si]));
    }
    const auto peakSpread = [] (const double* p)
    {
        return std::max ({ p[0], p[1], p[2] }) - std::min ({ p[0], p[1], p[2] });
    };
    const double resSpreadBefore = peakSpread (peakPass5);
    const double resSpreadAfter = peakSpread (peakProd);

    constexpr int kTrapResSamples = static_cast<int> (sr * 2.5);
    const auto trapBefore = wave9090::test::renderTrapResSquelch<wave9090::test::Pass5FilterVoiceManager> (sr, kTrapResSamples);
    const auto trapAfter = wave9090::test::renderTrapResSquelch<wave9090::test::ProdFilterVoiceManager> (sr, kTrapResSamples);
    const double trapFundHz = static_cast<double> (midiToHz (52));
    constexpr std::size_t kTrapFftLen = 1u << 17u;
    const auto trapFftTail = [kTrapFftLen] (const std::vector<float>& x)
    {
        if (x.size() >= kTrapFftLen)
            return std::vector<float> (x.end() - static_cast<std::ptrdiff_t> (kTrapFftLen), x.end());
        std::vector<float> pad (kTrapFftLen, 0.0f);
        const std::size_t n = std::min (x.size(), kTrapFftLen);
        std::copy (x.end() - static_cast<std::ptrdiff_t> (n), x.end(), pad.end() - static_cast<std::ptrdiff_t> (n));
        return pad;
    };
    const auto trapFftBefore = trapFftTail (trapBefore);
    const auto trapFftAfter = trapFftTail (trapAfter);
    const auto trapHfBefore = measureAliasPeakVsFundDb (trapFftBefore, sr, trapFundHz, 8000.0, 18000.0);
    const auto trapHfAfter = measureAliasPeakVsFundDb (trapFftAfter, sr, trapFundHz, 8000.0, 18000.0);

    const auto trapSpecBefore = computeAliasResidualSpectrum (trapFftBefore, sr, trapFundHz);
    const auto trapSpecAfter = computeAliasResidualSpectrum (trapFftAfter, sr, trapFundHz);
    writeAliasResidualSpectrumJson (outDir + "/wave9090-filter-res-harsh-before.json", trapSpecBefore);
    writeAliasResidualSpectrumJson (outDir + "/wave9090-filter-res-harsh-after.json", trapSpecAfter);
    writeTrapHarshSpectrumBundleJson (repoEvidenceDir + "/wave9090-filter-res-harsh-spectrum.json",
                                      trapSpecBefore,
                                      trapSpecAfter,
                                      trapHfBefore.peakVsFundDb,
                                      trapHfAfter.peakVsFundDb);

    auto trapWavBefore = trapBefore;
    auto trapWavAfter = trapAfter;
    normalizePeak (trapWavBefore, -0.5f);
    normalizePeak (trapWavAfter, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/trap-res-squelch-before.wav", trapWavBefore, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/trap-res-squelch-after.wav", trapWavAfter, static_cast<int> (sr));
    writeWavMono16 (outDir + "/trap-res-squelch-before.wav", trapWavBefore, static_cast<int> (sr));
    writeWavMono16 (outDir + "/trap-res-squelch-after.wav", trapWavAfter, static_cast<int> (sr));

    std::ofstream resOut (outDir + "/wave9090-filter-resonance-report.txt");
    std::ofstream resRepo (repoEvidenceDir + "/wave9090-filter-resonance-report.txt");
    auto resLine = [&] (const std::string& line)
    {
        resOut << line;
        resRepo << line;
        std::cout << line;
    };
    resLine ("# WAVE-9090 elite pass 6 — SVF resonance soft limiting (pass5 linear vs production)\n");
    for (int si = 0; si < 3; ++si)
    {
        resLine ("BEFORE_peak_gain_dB_sr_" + std::to_string (static_cast<int> (srsPass6[si])) + "=" + std::to_string (peakPass5[si]) + '\n');
        resLine ("AFTER_peak_gain_dB_sr_" + std::to_string (static_cast<int> (srsPass6[si])) + "=" + std::to_string (peakProd[si]) + '\n');
    }
    resLine ("peak_gain_spread_dB_BEFORE=" + std::to_string (resSpreadBefore) + '\n');
    resLine ("peak_gain_spread_dB_AFTER=" + std::to_string (resSpreadAfter) + '\n');
    resLine ("TRAP_hf_harsh_vs_fund_dB_8k_18k_BEFORE=" + std::to_string (trapHfBefore.peakVsFundDb) + '\n');
    resLine ("TRAP_hf_harsh_vs_fund_dB_8k_18k_AFTER=" + std::to_string (trapHfAfter.peakVsFundDb) + '\n');
    resLine ("delta_trap_hf_harsh_dB=" + std::to_string (trapHfAfter.peakVsFundDb - trapHfBefore.peakVsFundDb) + '\n');

    wave9090::test::Pass5FilterVoiceManager pfCpu;
    wave9090::test::ProdFilterVoiceManager prodCpu;
    wave9090::engine::VoiceManager prodEngineCpu;
    const double usPerSamplePass5Filter = medianUsPerSampleBench (pfCpu, sr, benchSamples);
    const double usPerSampleProdFilter = medianUsPerSampleBench (prodCpu, sr, benchSamples);
    const double usPerSampleProdEngine = medianUsPerSampleBench (prodEngineCpu, sr, benchSamples);
    const double pass6PairedDeltaPct = (usPerSampleProdFilter - usPerSamplePass5Filter) / usPerSamplePass5Filter * 100.0;
    const double pass6EngineDeltaVsPass5Pct =
        (usPerSampleProdEngine - kPass5EngineBaselineUsPerSample) / kPass5EngineBaselineUsPerSample * 100.0;

    const char* pass6CpuMethod =
        "paired_BenchVoiceManager_16voice_3s_44100Hz_warmup20_iters51_median";
    resLine (std::string ("pass6_cpu_method=") + pass6CpuMethod + '\n');
    resLine ("pass5_engine_baseline_us_per_sample=" + std::to_string (kPass5EngineBaselineUsPerSample) + '\n');
    resLine ("pass6_engine_median_us_per_sample=" + std::to_string (usPerSampleProdEngine) + '\n');
    resLine ("pass6_engine_delta_vs_pass5_baseline_percent=" + std::to_string (pass6EngineDeltaVsPass5Pct) + '\n');
    resLine ("pass6_paired_before_us_per_sample=" + std::to_string (usPerSamplePass5Filter) + '\n');
    resLine ("pass6_paired_after_us_per_sample=" + std::to_string (usPerSampleProdFilter) + '\n');
    resLine ("pass6_paired_cpu_delta_percent=" + std::to_string (pass6PairedDeltaPct) + '\n');

    const auto writePass6CpuBench = [&] (const std::string& path)
    {
        std::ofstream f (path);
        f << "# WAVE-9090 elite pass 6 CPU (stable median bench)\n";
        f << "method=" << pass6CpuMethod << '\n';
        f << "warmup_runs=" << kCpuBenchWarmupRuns << " measure_runs=" << kCpuBenchMeasureRuns << '\n';
        f << "pass5_engine_baseline_us_per_sample=" << kPass5EngineBaselineUsPerSample << '\n';
        f << "pass6_engine_median_us_per_sample=" << usPerSampleProdEngine << '\n';
        f << "pass6_engine_delta_vs_pass5_baseline_percent=" << pass6EngineDeltaVsPass5Pct << '\n';
        f << "pass6_paired_filter_before_us_per_sample=" << usPerSamplePass5Filter << '\n';
        f << "pass6_paired_filter_after_us_per_sample=" << usPerSampleProdFilter << '\n';
        f << "pass6_paired_filter_delta_percent=" << pass6PairedDeltaPct << '\n';
    };
    writePass6CpuBench (outDir + "/wave9090-pass6-cpu-bench.txt");
    writePass6CpuBench (repoEvidenceDir + "/wave9090-pass6-cpu-bench.txt");

    const auto writePass6Json = [&] (std::ofstream& j)
    {
        j << "{\n  \"pass\": 6,\n  \"focus\": \"filter_resonance_soft_limit\",\n";
        j << "  \"peak_gain_dB_before_44100\": " << peakPass5[0] << ",\n";
        j << "  \"peak_gain_dB_before_48000\": " << peakPass5[1] << ",\n";
        j << "  \"peak_gain_dB_before_96000\": " << peakPass5[2] << ",\n";
        j << "  \"peak_gain_dB_after_44100\": " << peakProd[0] << ",\n";
        j << "  \"peak_gain_dB_after_48000\": " << peakProd[1] << ",\n";
        j << "  \"peak_gain_dB_after_96000\": " << peakProd[2] << ",\n";
        j << "  \"peak_gain_spread_dB_before\": " << resSpreadBefore << ",\n";
        j << "  \"peak_gain_spread_dB_after\": " << resSpreadAfter << ",\n";
        j << "  \"trap_hf_harsh_dB_before\": " << trapHfBefore.peakVsFundDb << ",\n";
        j << "  \"trap_hf_harsh_dB_after\": " << trapHfAfter.peakVsFundDb << ",\n";
        j << "  \"cpu_method\": \"" << pass6CpuMethod << "\",\n";
        j << "  \"cpu_warmup_runs\": " << kCpuBenchWarmupRuns << ",\n";
        j << "  \"cpu_measure_runs\": " << kCpuBenchMeasureRuns << ",\n";
        j << "  \"pass5_engine_baseline_us_per_sample\": " << kPass5EngineBaselineUsPerSample << ",\n";
        j << "  \"pass6_engine_median_us_per_sample\": " << usPerSampleProdEngine << ",\n";
        j << "  \"pass6_engine_delta_vs_pass5_baseline_percent\": " << pass6EngineDeltaVsPass5Pct << ",\n";
        j << "  \"cpu_paired_filter_before_us\": " << usPerSamplePass5Filter << ",\n";
        j << "  \"cpu_paired_filter_after_us\": " << usPerSampleProdFilter << ",\n";
        j << "  \"cpu_paired_filter_delta_percent\": " << pass6PairedDeltaPct << "\n}\n";
    };
    std::ofstream pass6Json (outDir + "/wave9090-pass6-metrics.json");
    std::ofstream pass6JsonRepo (repoEvidenceDir + "/wave9090-pass6-metrics.json");
    writePass6Json (pass6Json);
    writePass6Json (pass6JsonRepo);

    if (resSpreadAfter > 1.35)
    {
        std::cerr << "Pass 6 resonance SR spread after=" << resSpreadAfter << '\n';
        return EXIT_FAILURE;
    }
    if (idleProd[0] > idlePass5[0] + 0.5 || idleProd[1] > idlePass5[1] + 0.5 || idleProd[2] > idlePass5[2] + 0.5)
    {
        std::cerr << "Pass 6 idle self-osc worse than pass5\n";
        return EXIT_FAILURE;
    }
    if (peakProd[0] > peakPass5[0] - 1.0)
    {
        std::cerr << "Pass 6 resonance peak not tamed\n";
        return EXIT_FAILURE;
    }
    if (trapHfAfter.peakVsFundDb > trapHfBefore.peakVsFundDb - 0.4)
    {
        std::cerr << "Pass 6 trap HF harshness target not met\n";
        return EXIT_FAILURE;
    }
    if (pass6PairedDeltaPct > 4.0 || pass6EngineDeltaVsPass5Pct > 4.0)
    {
        std::cerr << "Pass 6 CPU regression paired=" << pass6PairedDeltaPct << "% engine="
                  << pass6EngineDeltaVsPass5Pct << "%\n";
        return EXIT_FAILURE;
    }

    const auto subZipBefore = wave9090::test::measureSubAutomationZipper<wave9090::test::Pass6MacroVoiceManager> (sr);
    const auto subZipAfter = wave9090::test::measureSubAutomationZipper<wave9090::engine::VoiceManager> (sr);
    const double subDiffImproveDb = subZipBefore.diffRmsVsSignalRmsDb - subZipAfter.diffRmsVsSignalRmsDb;
    const double subJumpImproveDb = subZipBefore.maxJumpVsSustainRmsDb - subZipAfter.maxJumpVsSustainRmsDb;

    constexpr int kPass7DemoSamples = static_cast<int> (sr * 2.0);
    auto subDemoBefore = wave9090::test::renderSubAutomationDemo<wave9090::test::Pass6MacroVoiceManager> (sr, kPass7DemoSamples);
    auto subDemoAfter = wave9090::test::renderSubAutomationDemo<wave9090::engine::VoiceManager> (sr, kPass7DemoSamples);
    normalizePeak (subDemoBefore, -0.5f);
    normalizePeak (subDemoAfter, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/phonk-sub-automation-before.wav", subDemoBefore, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/phonk-sub-automation-after.wav", subDemoAfter, static_cast<int> (sr));

    wave9090::engine::VoiceManager pass7EngineCpu;
    const double pass7EngineMedianUs = medianUsPerSampleBench (pass7EngineCpu, sr, benchSamples);
    const double pass7EngineDeltaVsPass6Pct =
        (pass7EngineMedianUs - kPass6EngineBaselineUsPerSample) / kPass6EngineBaselineUsPerSample * 100.0;

    std::ofstream p7Out (outDir + "/wave9090-param-smooth-report.txt");
    std::ofstream p7Repo (repoEvidenceDir + "/wave9090-param-smooth-report.txt");
    auto p7Line = [&] (const std::string& line)
    {
        p7Out << line;
        p7Repo << line;
        std::cout << line;
    };
    p7Line ("# WAVE-9090 elite pass 7 — phonk sub block automation zipper (pass6 macro vs sub smoother)\n");
    p7Line ("automation_block_samples=64 sub_smoother_ms=18\n");
    p7Line ("sub_diff_rms_vs_signal_dB_BEFORE=" + std::to_string (subZipBefore.diffRmsVsSignalRmsDb) + '\n');
    p7Line ("sub_diff_rms_vs_signal_dB_AFTER=" + std::to_string (subZipAfter.diffRmsVsSignalRmsDb) + '\n');
    p7Line ("sub_max_jump_vs_sustain_dB_BEFORE=" + std::to_string (subZipBefore.maxJumpVsSustainRmsDb) + '\n');
    p7Line ("sub_max_jump_vs_sustain_dB_AFTER=" + std::to_string (subZipAfter.maxJumpVsSustainRmsDb) + '\n');
    p7Line ("sub_diff_improve_dB=" + std::to_string (subDiffImproveDb) + '\n');
    p7Line ("sub_jump_improve_dB=" + std::to_string (subJumpImproveDb) + '\n');
    p7Line ("pass7_cpu_method=VoiceManager_16voice_3s_44100Hz_warmup20_iters51_median\n");
    p7Line ("pass6_engine_baseline_us_per_sample=" + std::to_string (kPass6EngineBaselineUsPerSample) + '\n');
    p7Line ("pass7_engine_median_us_per_sample=" + std::to_string (pass7EngineMedianUs) + '\n');
    p7Line ("pass7_engine_delta_vs_pass6_baseline_percent=" + std::to_string (pass7EngineDeltaVsPass6Pct) + '\n');

    const auto writePass7CpuBench = [&] (const std::string& path)
    {
        std::ofstream f (path);
        f << "# WAVE-9090 elite pass 7 CPU (stable median bench)\n";
        f << "method=VoiceManager_16voice_3s_44100Hz_warmup20_iters51_median\n";
        f << "warmup_runs=" << kCpuBenchWarmupRuns << " measure_runs=" << kCpuBenchMeasureRuns << '\n';
        f << "pass6_engine_baseline_us_per_sample=" << kPass6EngineBaselineUsPerSample << '\n';
        f << "pass7_engine_median_us_per_sample=" << pass7EngineMedianUs << '\n';
        f << "pass7_engine_delta_vs_pass6_baseline_percent=" << pass7EngineDeltaVsPass6Pct << '\n';
    };
    writePass7CpuBench (outDir + "/wave9090-pass7-cpu-bench.txt");
    writePass7CpuBench (repoEvidenceDir + "/wave9090-pass7-cpu-bench.txt");

    const auto writePass7Json = [&] (std::ofstream& j)
    {
        j << "{\n  \"pass\": 7,\n  \"focus\": \"sub_level_param_smoothing\",\n";
        j << "  \"sub_diff_rms_vs_signal_dB_before\": " << subZipBefore.diffRmsVsSignalRmsDb << ",\n";
        j << "  \"sub_diff_rms_vs_signal_dB_after\": " << subZipAfter.diffRmsVsSignalRmsDb << ",\n";
        j << "  \"sub_diff_improve_dB\": " << subDiffImproveDb << ",\n";
        j << "  \"sub_jump_improve_dB\": " << subJumpImproveDb << ",\n";
        j << "  \"pass6_engine_baseline_us_per_sample\": " << kPass6EngineBaselineUsPerSample << ",\n";
        j << "  \"pass7_engine_median_us_per_sample\": " << pass7EngineMedianUs << ",\n";
        j << "  \"pass7_engine_delta_vs_pass6_percent\": " << pass7EngineDeltaVsPass6Pct << "\n}\n";
    };
    std::ofstream pass7Json (outDir + "/wave9090-pass7-metrics.json");
    std::ofstream pass7JsonRepo (repoEvidenceDir + "/wave9090-pass7-metrics.json");
    writePass7Json (pass7Json);
    writePass7Json (pass7JsonRepo);

    if (subDiffImproveDb < 1.4 || subJumpImproveDb < 3.0)
    {
        std::cerr << "Pass 7 sub zipper diff=" << subDiffImproveDb << " jump=" << subJumpImproveDb << '\n';
        return EXIT_FAILURE;
    }
    if (pass7EngineDeltaVsPass6Pct > 4.0)
    {
        std::cerr << "Pass 7 CPU regression vs pass6=" << pass7EngineDeltaVsPass6Pct << "%\n";
        return EXIT_FAILURE;
    }

    for (double passSr : { 44100.0, 48000.0 })
    {
        const auto resZipPass7 =
            wave9090::test::measureResAutomationZipper<wave9090::test::Pass7RawTanhVoiceManager> (passSr);
        const auto resZipPass8 = wave9090::test::measureResAutomationZipper<wave9090::engine::VoiceManager> (passSr);
        const double edgeImprove =
            resZipPass7.blockEdgeMaxJumpVsSustainRmsDb - resZipPass8.blockEdgeMaxJumpVsSustainRmsDb;
        std::cout << "pass8_res_sr_" << static_cast<int> (passSr) << " block_edge_improve_dB=" << edgeImprove << '\n';
        if (passSr == 44100.0 && edgeImprove < 0.35)
        {
            std::cerr << "Pass 8 res block-edge gate @44.1k=" << edgeImprove << '\n';
            return EXIT_FAILURE;
        }
    }

    const auto resZipBefore = wave9090::test::measureResAutomationZipper<wave9090::test::Pass7RawTanhVoiceManager> (sr);
    const auto resZipAfter = wave9090::test::measureResAutomationZipper<wave9090::engine::VoiceManager> (sr);
    const double resBlockEdgeImprove =
        resZipBefore.blockEdgeMaxJumpVsSustainRmsDb - resZipAfter.blockEdgeMaxJumpVsSustainRmsDb;
    const double resDiffImprove = resZipBefore.diffRmsVsSignalRmsDb - resZipAfter.diffRmsVsSignalRmsDb;

    const auto resAuto48Before =
        wave9090::test::measureResAutomationZipper<wave9090::test::Pass7RawTanhVoiceManager> (48000.0);
    const auto resAuto48After =
        wave9090::test::measureResAutomationZipper<wave9090::engine::VoiceManager> (48000.0);
    const double resBlockEdgeImprove48 =
        resAuto48Before.blockEdgeMaxJumpVsSustainRmsDb - resAuto48After.blockEdgeMaxJumpVsSustainRmsDb;

    constexpr int kPass8DemoSamples = static_cast<int> (sr * 2.0);
    auto resDemoBefore =
        wave9090::test::renderResAutomationDemo<wave9090::test::Pass7RawTanhVoiceManager> (sr, kPass8DemoSamples);
    auto resDemoAfter = wave9090::test::renderResAutomationDemo<wave9090::engine::VoiceManager> (sr, kPass8DemoSamples);
    normalizePeak (resDemoBefore, -0.5f);
    normalizePeak (resDemoAfter, -0.5f);
    writeWavMono16 (repoEvidenceDir + "/audio/trap-res-automation-before.wav", resDemoBefore, static_cast<int> (sr));
    writeWavMono16 (repoEvidenceDir + "/audio/trap-res-automation-after.wav", resDemoAfter, static_cast<int> (sr));

    wave9090::engine::VoiceManager pass8EngineCpu;
    const double pass8EngineMedianUs = medianUsPerSampleBench (pass8EngineCpu, sr, benchSamples);
    const double pass8EngineDeltaVsPass7Pct =
        (pass8EngineMedianUs - kPass7EngineBaselineUsPerSample) / kPass7EngineBaselineUsPerSample * 100.0;

    std::ofstream p8Out (outDir + "/wave9090-res-slew-align-report.txt");
    std::ofstream p8Repo (repoEvidenceDir + "/wave9090-res-slew-align-report.txt");
    auto p8Line = [&] (const std::string& line)
    {
        p8Out << line;
        p8Repo << line;
        std::cout << line;
    };
    p8Line ("# WAVE-9090 elite pass 8 — SVF resonance slew alignment (pass7 raw tanh drive vs R-matched soft-limit)\n");
    p8Line ("automation_block_samples=64 focus_metric=block_edge_max_jump_vs_sustain\n");
    p8Line ("res_block_edge_dB_BEFORE_44100=" + std::to_string (resZipBefore.blockEdgeMaxJumpVsSustainRmsDb) + '\n');
    p8Line ("res_block_edge_dB_AFTER_44100=" + std::to_string (resZipAfter.blockEdgeMaxJumpVsSustainRmsDb) + '\n');
    p8Line ("res_block_edge_improve_dB_44100=" + std::to_string (resBlockEdgeImprove) + '\n');
    p8Line ("res_block_edge_dB_BEFORE_48000=" + std::to_string (resAuto48Before.blockEdgeMaxJumpVsSustainRmsDb) + '\n');
    p8Line ("res_block_edge_dB_AFTER_48000=" + std::to_string (resAuto48After.blockEdgeMaxJumpVsSustainRmsDb) + '\n');
    p8Line ("res_block_edge_improve_dB_48000=" + std::to_string (resBlockEdgeImprove48) + '\n');
    p8Line ("res_diff_rms_vs_signal_dB_BEFORE_44100=" + std::to_string (resZipBefore.diffRmsVsSignalRmsDb) + '\n');
    p8Line ("res_diff_rms_vs_signal_dB_AFTER_44100=" + std::to_string (resZipAfter.diffRmsVsSignalRmsDb) + '\n');
    p8Line ("res_diff_improve_dB_44100=" + std::to_string (resDiffImprove) + '\n');
    p8Line ("pass8_cpu_method=VoiceManager_16voice_3s_44100Hz_warmup20_iters51_median\n");
    p8Line ("pass7_engine_baseline_us_per_sample=" + std::to_string (kPass7EngineBaselineUsPerSample) + '\n');
    p8Line ("pass8_engine_median_us_per_sample=" + std::to_string (pass8EngineMedianUs) + '\n');
    p8Line ("pass8_engine_delta_vs_pass7_baseline_percent=" + std::to_string (pass8EngineDeltaVsPass7Pct) + '\n');

    const auto writePass8CpuBench = [&] (const std::string& path)
    {
        std::ofstream f (path);
        f << "# WAVE-9090 elite pass 8 CPU (stable median bench)\n";
        f << "method=VoiceManager_16voice_3s_44100Hz_warmup20_iters51_median\n";
        f << "warmup_runs=" << kCpuBenchWarmupRuns << " measure_runs=" << kCpuBenchMeasureRuns << '\n';
        f << "pass7_engine_baseline_us_per_sample=" << kPass7EngineBaselineUsPerSample << '\n';
        f << "pass8_engine_median_us_per_sample=" << pass8EngineMedianUs << '\n';
        f << "pass8_engine_delta_vs_pass7_baseline_percent=" << pass8EngineDeltaVsPass7Pct << '\n';
    };
    writePass8CpuBench (outDir + "/wave9090-pass8-cpu-bench.txt");
    writePass8CpuBench (repoEvidenceDir + "/wave9090-pass8-cpu-bench.txt");

    const auto writePass8Json = [&] (std::ofstream& j)
    {
        j << "{\n  \"pass\": 8,\n  \"focus\": \"resonance_slew_tanh_align\",\n";
        j << "  \"res_block_edge_improve_dB_44100\": " << resBlockEdgeImprove << ",\n";
        j << "  \"res_block_edge_improve_dB_48000\": " << resBlockEdgeImprove48 << ",\n";
        j << "  \"res_diff_improve_dB_44100\": " << resDiffImprove << ",\n";
        j << "  \"pass7_engine_baseline_us_per_sample\": " << kPass7EngineBaselineUsPerSample << ",\n";
        j << "  \"pass8_engine_median_us_per_sample\": " << pass8EngineMedianUs << ",\n";
        j << "  \"pass8_engine_delta_vs_pass7_percent\": " << pass8EngineDeltaVsPass7Pct << "\n}\n";
    };
    std::ofstream pass8Json (outDir + "/wave9090-pass8-metrics.json");
    std::ofstream pass8JsonRepo (repoEvidenceDir + "/wave9090-pass8-metrics.json");
    writePass8Json (pass8Json);
    writePass8Json (pass8JsonRepo);

    if (resBlockEdgeImprove < 0.35)
    {
        std::cerr << "Pass 8 res block-edge 44.1k=" << resBlockEdgeImprove << '\n';
        return EXIT_FAILURE;
    }
    if (pass8EngineDeltaVsPass7Pct > 4.0)
    {
        std::cerr << "Pass 8 CPU regression vs pass7=" << pass8EngineDeltaVsPass7Pct << "%\n";
        return EXIT_FAILURE;
    }

    std::cout << "EliteMeasurements OK us/sample=" << usPerSample << '\n';
    return EXIT_SUCCESS;
}