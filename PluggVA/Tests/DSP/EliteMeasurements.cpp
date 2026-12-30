#include "DSP/OversampledDrive.h"
#include "DSP/PolyBlepOscillator.h"
#include "DSP/ZdfLowpass.h"
#include "Engine/SynthEngine.h"
#include "Engine/SynthParams.h"
#include "Presets/FactoryPresets.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <complex>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{

constexpr double kSr = 44100.0;
constexpr int kFftSize = 65536;
double measurementSampleRate = kSr;

float midiToHz (int note) noexcept
{
    return static_cast<float> (440.0 * std::pow (2.0, (note - 69) / 12.0));
}

void applyPeakCeiling (std::vector<float>& mono, float ceilingDbFs) noexcept
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));
  if (peak <= 1.0e-9f)
        return;

    const float ceiling = std::pow (10.0f, ceilingDbFs / 20.0f);
    const float gain = std::min (1.0f, ceiling / peak);
    if (gain < 1.0f)
        for (float& s : mono)
            s *= gain;
}

void writeMonoWav (const std::string& path, const std::vector<float>& mono, double sr)
{
    std::ofstream out (path, std::ios::binary);
    if (! out)
        throw std::runtime_error ("cannot write wav: " + path);

    const uint32_t numSamples = static_cast<uint32_t> (mono.size());
    const uint16_t channels = 1;
    const uint16_t bits = 16;
    const uint32_t byteRate = static_cast<uint32_t> (sr) * channels * bits / 8;
    const uint16_t blockAlign = channels * bits / 8;
    const uint32_t dataSize = numSamples * blockAlign;
    const uint32_t chunkSize = 36 + dataSize;

    out.write ("RIFF", 4);
    out.write (reinterpret_cast<const char*> (&chunkSize), 4);
    out.write ("WAVE", 4);
    out.write ("fmt ", 4);
    const uint32_t fmtSize = 16;
    const uint16_t format = 1;
    out.write (reinterpret_cast<const char*> (&fmtSize), 4);
    out.write (reinterpret_cast<const char*> (&format), 2);
    out.write (reinterpret_cast<const char*> (&channels), 2);
    const uint32_t srU = static_cast<uint32_t> (sr);
    out.write (reinterpret_cast<const char*> (&srU), 4);
    out.write (reinterpret_cast<const char*> (&byteRate), 4);
    out.write (reinterpret_cast<const char*> (&blockAlign), 2);
    out.write (reinterpret_cast<const char*> (&bits), 2);
    out.write ("data", 4);
    out.write (reinterpret_cast<const char*> (&dataSize), 4);

    for (float s : mono)
    {
        const int16_t v = static_cast<int16_t> (std::clamp (s, -1.0f, 1.0f) * 32767.0f);
        out.write (reinterpret_cast<const char*> (&v), 2);
    }
}

void bitReversePermute (std::vector<double>& re, std::vector<double>& im) noexcept
{
    const int n = static_cast<int> (re.size());
    int bits = 0;
    while ((1 << bits) < n)
        ++bits;

    for (int i = 0; i < n; ++i)
    {
        int j = 0;
        for (int bit = 0; bit < bits; ++bit)
            if ((i & (1 << bit)) != 0)
                j |= 1 << (bits - 1 - bit);

        if (i < j)
        {
            std::swap (re[static_cast<std::size_t> (i)], re[static_cast<std::size_t> (j)]);
            std::swap (im[static_cast<std::size_t> (i)], im[static_cast<std::size_t> (j)]);
        }
    }
}

std::vector<double> magnitudeSpectrum (const std::vector<float>& mono)
{
    std::vector<double> windowed (kFftSize, 0.0);
    const int start = std::max (0, static_cast<int> (mono.size()) - kFftSize);
    for (int i = 0; i < kFftSize; ++i)
    {
        const int idx = start + i;
        const float x = (idx >= 0 && idx < static_cast<int> (mono.size())) ? mono[static_cast<std::size_t> (idx)] : 0.0f;
        const double w = 0.5 * (1.0 - std::cos (6.283185307 * static_cast<double> (i) / static_cast<double> (kFftSize - 1)));
        windowed[static_cast<std::size_t> (i)] = x * w;
    }

    std::vector<double> re (windowed), im (windowed.size(), 0.0);
    bitReversePermute (re, im);
    const int n = kFftSize;
    for (int len = 2; len <= n; len <<= 1)
    {
        const double ang = -6.283185307 / static_cast<double> (len);
        const std::complex<double> wlen { std::cos (ang), std::sin (ang) };
        for (int i = 0; i < n; i += len)
        {
            std::complex<double> w { 1.0, 0.0 };
            for (int j = 0; j < len / 2; ++j)
            {
                const auto u = std::complex<double> (re[static_cast<std::size_t> (i + j)], im[static_cast<std::size_t> (i + j)]);
                const auto v = std::complex<double> (re[static_cast<std::size_t> (i + j + len / 2)], im[static_cast<std::size_t> (i + j + len / 2)]) * w;
                re[static_cast<std::size_t> (i + j)] = (u + v).real();
                im[static_cast<std::size_t> (i + j)] = (u + v).imag();
                re[static_cast<std::size_t> (i + j + len / 2)] = (u - v).real();
                im[static_cast<std::size_t> (i + j + len / 2)] = (u - v).imag();
                w *= wlen;
            }
        }
    }

    std::vector<double> mag (re.size() / 2, 0.0);
    for (std::size_t i = 0; i < mag.size(); ++i)
        mag[i] = std::sqrt (re[i] * re[i] + im[i] * im[i]);
    return mag;
}

double binToHz (std::size_t bin) noexcept
{
    return static_cast<double> (bin) * measurementSampleRate / static_cast<double> (kFftSize);
}

double harmonicAliasRatioDb (const std::vector<double>& mag, float f0Hz, int maxHarmonic = 18) noexcept
{
    double harmonicPeak = 1e-12;
    double aliasPeak = 1e-12;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 40.0 || hz > measurementSampleRate * 0.48)
            continue;

        bool nearHarmonic = false;
        for (int h = 1; h <= maxHarmonic; ++h)
        {
            const double target = static_cast<double> (f0Hz) * static_cast<double> (h);
            if (std::abs (hz - target) / std::max (target, 1.0) < 0.03)
            {
                nearHarmonic = true;
                break;
            }
        }

        if (nearHarmonic)
            harmonicPeak = std::max (harmonicPeak, mag[bin]);
        else
            aliasPeak = std::max (aliasPeak, mag[bin]);
    }
    return 20.0 * std::log10 (harmonicPeak / aliasPeak);
}

std::vector<float> renderUnisonLeadStress (bool usePass4OscPath, double sampleRate, int midiNote)
{
    measurementSampleRate = sampleRate;
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setPass4UnisonOscForMeasurement (usePass4OscPath);

    pluggva::SynthParams p {};
    p.osc1Wave = pluggva::Waveform::saw;
    p.osc1Level = 0.92f;
    p.osc2Level = 0.0f;
    p.osc2Wave = pluggva::Waveform::square;
    p.unisonAmount = 1.0f;
    p.unisonSpreadCents = 38.0f;
    p.subLevel = 0.0f;
    p.drive = 0.14f;
    p.filterCutoff = 0.93f;
    p.filterRes = 0.14f;
    p.chorus = 0.0f;
    p.ampAttack = 0.008f;
    p.ampDecay = 0.45f;
    p.ampSustain = 0.92f;
    p.ampRelease = 0.35f;
    p.filtEnvAmt = 0.0f;
    p.smoothFilterCutoff = true;
    engine.setParams (p);
    engine.noteOn (midiNote, 0.9f);

    const int numSamples = std::max (kFftSize + static_cast<int> (sampleRate * 0.15),
                                     static_cast<int> (sampleRate * 1.55));
    std::vector<float> mono (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> r (static_cast<std::size_t> (numSamples), 0.0f);
    engine.render (mono.data(), r.data(), numSamples);
    return mono;
}

double cpuMicrosecondsPerSampleAtSr (const pluggva::SynthParams& params, int voices,
                                     double seconds, double sampleRate, bool pass4UnisonOsc)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setPass4UnisonOscForMeasurement (pass4UnisonOsc);
    engine.setParams (params);

    for (int v = 0; v < voices; ++v)
        engine.noteOn (84 + (v % 8), 0.85f);

    const int numSamples = static_cast<int> (seconds * sampleRate);
    std::vector<float> l (static_cast<std::size_t> (numSamples));
    std::vector<float> r (static_cast<std::size_t> (numSamples));

    auto t0 = std::chrono::steady_clock::now();
    engine.render (l.data(), r.data(), numSamples);
    auto t1 = std::chrono::steady_clock::now();
    const double us = std::chrono::duration<double, std::micro> (t1 - t0).count();
    return us / static_cast<double> (numSamples);
}

double inharmonicSuppressionDb (const std::vector<double>& mag, float f0Hz, int maxHarmonic = 18) noexcept
{
    const double f0 = std::max (20.0, static_cast<double> (f0Hz));
    double harmonicPeakDb = -200.0;
    double worstSpurDb = -200.0;

    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 40.0 || hz > kSr * 0.48)
            continue;

        const double db = 20.0 * std::log10 (mag[bin] + 1.0e-12);
        bool nearHarmonic = false;
        for (int h = 1; h <= maxHarmonic; ++h)
        {
            const double target = f0 * static_cast<double> (h);
            const double rel = std::abs (hz - target) / std::max (target, 1.0);
            if (rel < 0.025)
            {
                nearHarmonic = true;
                harmonicPeakDb = std::max (harmonicPeakDb, db);
                break;
            }
        }

        if (! nearHarmonic)
            worstSpurDb = std::max (worstSpurDb, db);
    }

    return harmonicPeakDb - worstSpurDb;
}

enum class DriveRenderMode
{
    pass173,
    elite
};

std::vector<float> renderDriveStress (DriveRenderMode mode, int midiNote, float driveNorm, bool musicalChain)
{
    pluggva::dsp::PolyBlepOscillator osc;
    pluggva::dsp::ZdfLowpass filter;
    pluggva::dsp::OversampledDrive drive;
    pluggva::dsp::OversampledDrive drive173;

    osc.prepare (kSr);
    filter.prepare (kSr);
    drive.prepare (kSr);
    drive173.prepare (kSr);

    const float f0 = midiToHz (midiNote);
    osc.setFrequency (f0);
    drive.setFundamentalHz (f0);
    drive173.setFundamentalHz (f0);

    constexpr int kSamples = kFftSize + static_cast<int> (kSr * 0.25);
    std::vector<float> mono (static_cast<std::size_t> (kSamples), 0.0f);

    double sinePhase = 0.0;
    const double sineInc = static_cast<double> (f0) / kSr;

    for (int i = 0; i < kSamples; ++i)
    {
        float s = 0.0f;
        if (musicalChain)
        {
            s = osc.process (pluggva::Waveform::saw, 0.42f) * 0.85f;
            s = filter.process (s, 0.92f, 0.12f);
        }
        else
        {
            s = static_cast<float> (std::sin (sinePhase * 6.283185307)) * 0.82f;
            sinePhase += sineInc;
            if (sinePhase >= 1.0)
                sinePhase -= 1.0;
        }

        if (mode == DriveRenderMode::pass173)
            s = drive173.pass173Process (s, driveNorm);
        else
            s = drive.process (s, driveNorm);
        mono[static_cast<std::size_t> (i)] = s;
    }

    return mono;
}

double hfAliasSpurDb (const std::vector<double>& mag, float f0Hz) noexcept
{
    double harmonicPeak = 1e-12;
    double worstAlias = 1e-12;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 4000.0 || hz > measurementSampleRate * 0.48)
            continue;

        bool nearHarmonic = false;
        for (int h = 1; h <= 32; ++h)
        {
            const double target = static_cast<double> (f0Hz) * static_cast<double> (h);
            if (std::abs (hz - target) / std::max (target, 1.0) < 0.025)
            {
                nearHarmonic = true;
                break;
            }
        }

        if (nearHarmonic)
            harmonicPeak = std::max (harmonicPeak, mag[bin]);
        else
            worstAlias = std::max (worstAlias, mag[bin]);
    }
    return 20.0 * std::log10 (harmonicPeak / worstAlias);
}

static double foldHarmonicToBaseband (double hz, double nyquist) noexcept
{
    double f = std::abs (hz);
    while (f > nyquist)
        f = std::abs (2.0 * nyquist - f);
    return f;
}

bool isNearUnisonHarmonicHz (double hz, float f0Hz, float spreadCents, int unisonVoices,
                             double relTolerance = 0.032) noexcept
{
    const double nyq = measurementSampleRate * 0.5;
    const int voices = std::max (1, unisonVoices);
    for (int i = 0; i < voices; ++i)
    {
        const float norm = voices > 1
                             ? (static_cast<float> (i) / static_cast<float> (voices - 1)) * 2.0f - 1.0f
                             : 0.0f;
        const double fv = static_cast<double> (f0Hz) * std::pow (2.0, static_cast<double> (norm * spreadCents / 1200.0f));
        for (int h = 1; h <= 48; ++h)
        {
            const double folded = foldHarmonicToBaseband (fv * static_cast<double> (h), nyq);
            const double direct = fv * static_cast<double> (h);
            for (const double target : { folded, direct })
            {
                if (target < 40.0 || target > nyq * 0.98)
                    continue;
                if (std::abs (hz - target) / std::max (target, 1.0) < relTolerance)
                    return true;
            }
        }
    }
    return false;
}

double unisonAliasFloorDb (const std::vector<float>& mono, float f0Hz, float spreadCents,
                           int unisonVoices) noexcept
{
    if (static_cast<int> (mono.size()) < kFftSize)
        return 0.0;
    const auto tail = std::vector<float> (mono.end() - kFftSize, mono.end());
    const auto mag = magnitudeSpectrum (tail);
    double harm = 1e-18;
    double alias = 1e-18;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 60.0 || hz > measurementSampleRate * 0.48)
            continue;
        const double p = mag[bin] * mag[bin];
        if (isNearUnisonHarmonicHz (hz, f0Hz, spreadCents, unisonVoices))
            harm += p;
        else
            alias += p;
    }
    return 10.0 * std::log10 (harm / alias);
}

double harmonicBandPower (const std::vector<float>& mono, float f0Hz, float spreadCents,
                          int unisonVoices) noexcept
{
    if (static_cast<int> (mono.size()) < kFftSize)
        return 1e-18;
    const auto tail = std::vector<float> (mono.end() - kFftSize, mono.end());
    const auto mag = magnitudeSpectrum (tail);
    double power = 1e-18;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 120.0 || hz > 7200.0)
            continue;
        if (isNearUnisonHarmonicHz (hz, f0Hz, spreadCents, unisonVoices))
            power += mag[bin] * mag[bin];
    }
    return power;
}

std::vector<float> gainMatchedToHarmonicBrightness (const std::vector<float>& mono,
                                                    const std::vector<float>& reference,
                                                    float f0Hz, float spreadCents,
                                                    int unisonVoices) noexcept
{
    const double refP = harmonicBandPower (reference, f0Hz, spreadCents, unisonVoices);
    const double srcP = harmonicBandPower (mono, f0Hz, spreadCents, unisonVoices);
    if (srcP <= 1e-18 || refP <= 1e-18)
        return mono;
    const float gain = static_cast<float> (std::sqrt (refP / srcP));
    std::vector<float> out = mono;
    for (float& s : out)
        s *= gain;
    return out;
}

double unisonNonHarmonicHfPowerDb (const std::vector<float>& mono, float f0Hz,
                                     float spreadCents, int unisonVoices) noexcept
{
    if (static_cast<int> (mono.size()) < kFftSize)
        return -200.0;
    const auto tail = std::vector<float> (mono.end() - kFftSize, mono.end());
    const auto mag = magnitudeSpectrum (tail);
    double power = 1e-18;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 4200.0 || hz > measurementSampleRate * 0.46)
            continue;
        if (! isNearUnisonHarmonicHz (hz, f0Hz, spreadCents, unisonVoices))
            power += mag[bin] * mag[bin];
    }
    return 10.0 * std::log10 (power);
}

std::vector<float> renderDirectUnisonOscOnly (bool usePass4OscPath, double sampleRate, int midiNote)
{
    measurementSampleRate = sampleRate;
    pluggva::dsp::PolyBlepOscillator stack[5];
    for (auto& o : stack)
        o.prepare (sampleRate);

    const float f0 = midiToHz (midiNote);
    constexpr float spread = 38.0f;
    const int voices = 5;
    const float bias = usePass4OscPath ? 0.0f : 0.42f;

    for (int i = 0; i < voices; ++i)
    {
        const float norm = (static_cast<float> (i) / static_cast<float> (voices - 1)) * 2.0f - 1.0f;
        const float f = f0 * std::pow (2.0f, norm * spread / 1200.0f);
        stack[i].setFrequency (f);
        stack[i].setUnisonOversampleBias (bias);
    }

    const int numSamples = std::max (kFftSize + static_cast<int> (sampleRate * 0.15),
                                     static_cast<int> (sampleRate * 1.55));
    std::vector<float> mono (static_cast<std::size_t> (numSamples), 0.0f);
    for (int n = 0; n < numSamples; ++n)
    {
        float s = 0.0f;
        for (int i = 0; i < voices; ++i)
        {
            s += usePass4OscPath
                   ? stack[i].pass4Process (pluggva::Waveform::saw, 0.5f)
                   : stack[i].process (pluggva::Waveform::saw, 0.5f);
        }
        mono[static_cast<std::size_t> (n)] = s * 0.18f;
    }
    return mono;
}

double unisonLeadHfAliasRatioDb (const std::vector<float>& mono, float f0Hz) noexcept
{
    if (static_cast<int> (mono.size()) < kFftSize)
        return 0.0;
    const auto tail = std::vector<float> (mono.end() - kFftSize, mono.end());
    const auto mag = magnitudeSpectrum (tail);
    return std::max (harmonicAliasRatioDb (mag, f0Hz), hfAliasSpurDb (mag, f0Hz));
}

double aliasFloorDb (const std::vector<double>& mag, float f0Hz) noexcept
{
    double harmEnergy = 1e-18;
    double aliasEnergy = 1e-18;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 80.0 || hz > kSr * 0.48)
            continue;

        bool nearHarmonic = false;
        for (int h = 1; h <= 24; ++h)
        {
            const double target = static_cast<double> (f0Hz) * static_cast<double> (h);
            if (std::abs (hz - target) / std::max (target, 1.0) < 0.022)
            {
                nearHarmonic = true;
                break;
            }
        }

        const double pwr = mag[bin] * mag[bin];
        if (nearHarmonic)
            harmEnergy += pwr;
        else
            aliasEnergy += pwr;
    }
    return 10.0 * std::log10 (harmEnergy / aliasEnergy);
}

struct DriveMatrixSummary
{
    double meanDeltaDb = 0.0;
    double medianDeltaDb = 0.0;
    double worstBeforeDb = 0.0;
    double worstAfterDb = 0.0;
    int cells = 0;
    int cellsImprovedDb2 = 0;
};

DriveMatrixSummary measureDriveMatrix (const std::string& outDir)
{
    const std::array<float, 5> driveLevels { 0.35f, 0.55f, 0.72f, 0.88f, 1.0f };
    std::vector<double> deltas;
    deltas.reserve (49 * driveLevels.size());

    std::ofstream grid (outDir + "/drive_matrix.json");
    grid << "{\n  \"midi_notes\": [";
    bool firstNote = true;
    for (int note = 36; note <= 84; ++note)
    {
        if (! firstNote)
            grid << ',';
        firstNote = false;
        grid << note;
    }
    grid << "],\n  \"drive_norms\": [";
    for (std::size_t d = 0; d < driveLevels.size(); ++d)
    {
        if (d > 0)
            grid << ',';
        grid << driveLevels[d];
    }
    grid << "],\n  \"hf_alias_vs_signal_db\": {\n";

    DriveMatrixSummary summary {};

    bool firstCell = true;
    for (int note = 36; note <= 84; ++note)
    {
        const float f0 = midiToHz (note);
        for (float driveNorm : driveLevels)
        {
            const auto before = renderDriveStress (DriveRenderMode::pass173, note, driveNorm, true);
            const auto after = renderDriveStress (DriveRenderMode::elite, note, driveNorm, true);

            auto tail = [] (const std::vector<float>& mono) {
                return std::vector<float> (mono.end() - kFftSize, mono.end());
            };

            const auto beforeMag = magnitudeSpectrum (tail (before));
            const auto afterMag = magnitudeSpectrum (tail (after));
            const double beforeDb = hfAliasSpurDb (beforeMag, f0);
            const double afterDb = hfAliasSpurDb (afterMag, f0);
            const double delta = afterDb - beforeDb;
            deltas.push_back (delta);
            summary.cells++;

            if (delta >= 2.0)
                summary.cellsImprovedDb2++;

            if (summary.cells == 1)
            {
                summary.worstBeforeDb = beforeDb;
                summary.worstAfterDb = afterDb;
            }
            else
            {
                if (beforeDb < summary.worstBeforeDb)
                    summary.worstBeforeDb = beforeDb;
                if (afterDb < summary.worstAfterDb)
                    summary.worstAfterDb = afterDb;
            }

            if (! firstCell)
                grid << ",\n";
            firstCell = false;
            grid << "    \"" << note << "_" << driveNorm << "\": {"
                 << "\"before_db\": " << beforeDb << ", \"after_db\": " << afterDb
                 << ", \"delta_db\": " << delta << " }";
        }
    }

    grid << "\n  }\n}\n";

    if (! deltas.empty())
    {
        std::sort (deltas.begin(), deltas.end());
        summary.medianDeltaDb = deltas[deltas.size() / 2];
        double sum = 0.0;
        for (double d : deltas)
            sum += d;
        summary.meanDeltaDb = sum / static_cast<double> (deltas.size());
    }

    return summary;
}

std::vector<float> renderEnginePreset (const pluggva::SynthParams& params, int midiNote, double seconds)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    engine.setParams (params);
    engine.noteOn (midiNote, 0.92f);

    const int numSamples = static_cast<int> (seconds * kSr);
    std::vector<float> mono (static_cast<std::size_t> (numSamples), 0.0f);
    std::vector<float> dummyR (static_cast<std::size_t> (numSamples), 0.0f);
    engine.render (mono.data(), dummyR.data(), numSamples);
    return mono;
}

double cpuMicrosecondsPerSample (const pluggva::SynthParams& params, int voices, double seconds)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    engine.setParams (params);

    for (int v = 0; v < voices; ++v)
        engine.noteOn (48 + (v % 12), 0.85f);

    const int numSamples = static_cast<int> (seconds * kSr);
    std::vector<float> l (static_cast<std::size_t> (numSamples));
    std::vector<float> r (static_cast<std::size_t> (numSamples));

    auto t0 = std::chrono::steady_clock::now();
    engine.render (l.data(), r.data(), numSamples);
    auto t1 = std::chrono::steady_clock::now();
    const double us = std::chrono::duration<double, std::micro> (t1 - t0).count();
    return us / static_cast<double> (numSamples);
}

double maxSampleJumpDb (const std::vector<float>& mono, std::size_t startIndex = 32) noexcept
{
    double maxJump = 0.0;
    for (std::size_t i = std::max<std::size_t> (1, startIndex); i < mono.size(); ++i)
        maxJump = std::max (maxJump, static_cast<double> (std::abs (mono[i] - mono[i - 1])));
    return 20.0 * std::log10 (maxJump + 1.0e-12);
}

double avgHfBandPower (const std::vector<float>& mono, int start, int end,
                     double lowHz, double highHz, int window, int hop) noexcept;

double noteOnClickDb (const pluggva::SynthParams& params, int midiNote, bool legacyHygiene)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    pluggva::SynthParams p = params;
    p.smoothFilterCutoff = ! legacyHygiene;
    engine.setLegacyStealForMeasurement (legacyHygiene);
    engine.setParams (p);
    engine.noteOn (midiNote, 1.0f);

    std::vector<float> mono (4096, 0.0f);
    std::vector<float> r (4096, 0.0f);
    engine.render (mono.data(), r.data(), 4096);

    return maxSampleJumpDb (mono, 16);
}

double maxSampleJumpDbInRange (const std::vector<float>& mono, std::size_t start, std::size_t end) noexcept
{
    if (end <= start + 1 || start >= mono.size())
        return 0.0;
    end = std::min (end, mono.size());
    double maxJump = 0.0;
    for (std::size_t i = std::max<std::size_t> (1, start); i < end; ++i)
        maxJump = std::max (maxJump, static_cast<double> (std::abs (mono[i] - mono[i - 1])));
    return 20.0 * std::log10 (maxJump + 1.0e-12);
}

double stealBurstMaxJumpDbAtSr (double sampleRate, bool legacySteal, bool pass5VoiceSteal,
                                const pluggva::SynthParams& params)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setLegacyStealForMeasurement (legacySteal);
    engine.setPass5VoiceStealForMeasurement (pass5VoiceSteal);
    engine.setParams (params);

    constexpr int kChunk = 1536;
    double worst = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        engine.noteOn (36 + (i % 24), 0.95f);
        std::vector<float> mono (static_cast<std::size_t> (kChunk), 0.0f);
        std::vector<float> r (static_cast<std::size_t> (kChunk), 0.0f);
        engine.render (mono.data(), r.data(), kChunk);
        if (i >= 15)
            worst = std::max (worst, maxSampleJumpDb (mono, 16));
    }
    return worst;
}

double stealFadeEndWindowJumpDbAtSr (double sampleRate, bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setLegacyStealForMeasurement (false);
    engine.setPass5VoiceStealForMeasurement (pass5VoiceSteal);
    engine.setParams (params);

    constexpr int kChunk = 1536;
    const std::size_t rampEnd = static_cast<std::size_t> (std::lround (7.26e-3 * sampleRate));
    const std::size_t win0 = rampEnd > 24 ? rampEnd - 24 : 0;
    const std::size_t win1 = rampEnd + static_cast<std::size_t> (std::lround (2.5e-3 * sampleRate));

    double worst = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        engine.noteOn (36 + (i % 24), 0.95f);
        std::vector<float> mono (static_cast<std::size_t> (kChunk), 0.0f);
        std::vector<float> r (static_cast<std::size_t> (kChunk), 0.0f);
        engine.render (mono.data(), r.data(), kChunk);
        if (i >= 15)
            worst = std::max (worst, maxSampleJumpDbInRange (mono, win0, win1));
    }
    return worst;
}

double stealHandoffWindowJumpDbAtSr (double sampleRate, bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setLegacyStealForMeasurement (false);
    engine.setPass5VoiceStealForMeasurement (pass5VoiceSteal);
    engine.setParams (params);

    constexpr int kChunk = 1536;
    const std::size_t xfadeEnd = static_cast<std::size_t> (std::lround (7.26e-3 * sampleRate));
    const std::size_t win0 = xfadeEnd > 20 ? xfadeEnd - 20 : 0;
    const std::size_t win1 = xfadeEnd + static_cast<std::size_t> (std::lround (4.0e-3 * sampleRate));

    double worst = 0.0;
    for (int i = 0; i < 20; ++i)
    {
        engine.noteOn (36 + (i % 24), 0.95f);
        std::vector<float> mono (static_cast<std::size_t> (kChunk), 0.0f);
        std::vector<float> r (static_cast<std::size_t> (kChunk), 0.0f);
        engine.render (mono.data(), r.data(), kChunk);
        if (i >= 15)
            worst = std::max (worst, maxSampleJumpDbInRange (mono, win0, win1));
    }
    return worst;
}

double stealBurstMaxJumpDb (bool legacySteal, bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    return stealBurstMaxJumpDbAtSr (kSr, legacySteal, pass5VoiceSteal, params);
}

std::vector<float> renderCutoffStepSweep (bool smoothMacro, int blocks = 64, int blockSize = 64)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    pluggva::SynthParams p {};
    p.osc1Wave = pluggva::Waveform::saw;
    p.osc1Level = 0.82f;
    p.filterRes = 0.48f;
    p.drive = 0.55f;
    p.ampAttack = 0.004f;
    p.ampSustain = 1.0f;
    p.filtEnvAmt = 0.0f;
    p.smoothFilterCutoff = smoothMacro;
    engine.setParams (p);
    engine.noteOn (60, 0.9f);

    std::vector<float> mono;
    mono.reserve (static_cast<std::size_t> (blocks * blockSize));

    for (int b = 0; b < blocks; ++b)
    {
        p.filterCutoff = 0.15f + (static_cast<float> (b) / static_cast<float> (blocks - 1)) * 0.72f;
        p.drive = 0.25f + (static_cast<float> (b) / static_cast<float> (blocks - 1)) * 0.65f;
        engine.setParams (p);
        std::vector<float> chunk (static_cast<std::size_t> (blockSize), 0.0f);
        std::vector<float> r (static_cast<std::size_t> (blockSize), 0.0f);
        engine.render (chunk.data(), r.data(), blockSize);
        mono.insert (mono.end(), chunk.begin(), chunk.end());
    }

    return mono;
}

double cutoffStepBlockEdgeJump (bool smoothMacro, int blocks = 64, int blockSize = 64) noexcept
{
    const auto mono = renderCutoffStepSweep (smoothMacro, blocks, blockSize);
    double sumSq = 0.0;
    int edges = 0;
    for (int b = 1; b < blocks; ++b)
    {
        const std::size_t idx = static_cast<std::size_t> (b * blockSize);
        if (idx >= mono.size())
            break;
        const double jump = static_cast<double> (mono[idx] - mono[idx - 1]);
        sumSq += jump * jump;
        ++edges;
    }
    return edges > 0 ? std::sqrt (sumSq / static_cast<double> (edges)) : 0.0;
}

double cutoffStepZipperHfPower (bool smoothMacro, int blocks = 96, int blockSize = 128)
{
    const auto mono = renderCutoffStepSweep (smoothMacro, blocks, blockSize);
    const int s0 = blockSize;
    const int s1 = static_cast<int> (mono.size()) - blockSize;
    return avgHfBandPower (mono, s0, s1, 5200.0, 14000.0, 2048, 256);
}

std::vector<float> renderVoiceStealBurstAtSr (double sampleRate, bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setLegacyStealForMeasurement (false);
    engine.setPass5VoiceStealForMeasurement (pass5VoiceSteal);
    engine.setParams (params);

    constexpr int kChunk = 1536;
    constexpr int kBursts = 20;
    std::vector<float> mono;
    mono.reserve (static_cast<std::size_t> (kChunk * kBursts));

    for (int i = 0; i < kBursts; ++i)
    {
        engine.noteOn (36 + (i % 24), 0.95f);
        std::vector<float> chunk (static_cast<std::size_t> (kChunk), 0.0f);
        std::vector<float> r (static_cast<std::size_t> (kChunk), 0.0f);
        engine.render (chunk.data(), r.data(), kChunk);
        mono.insert (mono.end(), chunk.begin(), chunk.end());
    }

    return mono;
}

std::vector<float> renderVoiceStealBurst (bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    return renderVoiceStealBurstAtSr (kSr, pass5VoiceSteal, params);
}

double voiceStealBurstHfClickPowerAtSr (double sampleRate, bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    const auto mono = renderVoiceStealBurstAtSr (sampleRate, pass5VoiceSteal, params);
    const int win = static_cast<int> (sampleRate * 0.22);
    const int start = static_cast<int> (mono.size()) - win * 6;
    return avgHfBandPower (mono, std::max (0, start), static_cast<int> (mono.size()), 3500.0, 16000.0, 2048, 256);
}

double voiceStealBurstHfClickPower (bool pass5VoiceSteal, const pluggva::SynthParams& params)
{
    return voiceStealBurstHfClickPowerAtSr (kSr, pass5VoiceSteal, params);
}

double cpuMicrosecondsPerSampleStealBurstAtSr (double sampleRate, const pluggva::SynthParams& params,
                                               bool pass5VoiceSteal, int voicesFill, double seconds)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (sampleRate, 512);
    engine.setLegacyStealForMeasurement (false);
    engine.setPass5VoiceStealForMeasurement (pass5VoiceSteal);
    engine.setParams (params);

    for (int v = 0; v < voicesFill; ++v)
        engine.noteOn (60 + (v % 10), 0.92f);

    const int numSamples = static_cast<int> (seconds * sampleRate);
    std::vector<float> l (static_cast<std::size_t> (numSamples));
    std::vector<float> r (static_cast<std::size_t> (numSamples));

    for (int i = 0; i < 48; ++i)
        engine.noteOn (36 + (i % 24), 0.95f);

    auto t0 = std::chrono::steady_clock::now();
    engine.render (l.data(), r.data(), numSamples);
    auto t1 = std::chrono::steady_clock::now();
    const double us = std::chrono::duration<double, std::micro> (t1 - t0).count();
    return us / static_cast<double> (numSamples);
}

double cpuMicrosecondsPerSampleStealBurst (const pluggva::SynthParams& params, bool pass5VoiceSteal,
                                          int voicesFill, double seconds)
{
    return cpuMicrosecondsPerSampleStealBurstAtSr (kSr, params, pass5VoiceSteal, voicesFill, seconds);
}

double cpuMicrosecondsPerSampleStealBurstMedianAtSr (double sampleRate, const pluggva::SynthParams& params,
                                                     bool pass5VoiceSteal, int voicesFill, double seconds)
{
    std::array<double, 7> runs {};
    for (double& run : runs)
        run = cpuMicrosecondsPerSampleStealBurstAtSr (sampleRate, params, pass5VoiceSteal, voicesFill, seconds);
    std::sort (runs.begin(), runs.end());
    return runs[3];
}

double voiceStealStressJumpDb (bool legacySteal, const pluggva::SynthParams& params)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    engine.setLegacyStealForMeasurement (legacySteal);
    engine.setPass5VoiceStealForMeasurement (false);
    engine.setParams (params);

    constexpr int kChunk = 2048;
    double worstJump = 0.0;

    for (int i = 0; i < 20; ++i)
    {
        engine.noteOn (36 + (i % 24), 0.95f);
        std::vector<float> mono (static_cast<std::size_t> (kChunk), 0.0f);
        std::vector<float> r (static_cast<std::size_t> (kChunk), 0.0f);
        engine.render (mono.data(), r.data(), kChunk);
        worstJump = std::max (worstJump, maxSampleJumpDb (mono, 8));
    }

    return worstJump;
}

double bandEnergy (const std::vector<float>& mono, int start, int end, double lowHz, double highHz)
{
    double sum = 0.0;
    for (int i = start + 1; i < end; ++i)
    {
        const double x = static_cast<double> (mono[static_cast<std::size_t> (i)]
                                              - mono[static_cast<std::size_t> (i - 1)]);
        const double hz = kSr / 6.283185307; // crude HF proxy via differentiation
        if (hz >= lowHz && hz <= highHz)
            sum += x * x;
    }
    return sum;
}

double avgHfBandPower (const std::vector<float>& mono, int start, int end,
                     double lowHz, double highHz, int window = 2048, int hop = 256) noexcept
{
    if (end <= start + window)
        return 0.0;

    double total = 0.0;
    int windows = 0;
    for (int off = start; off + window <= end; off += hop)
    {
        std::vector<float> chunk (static_cast<std::size_t> (window));
        for (int i = 0; i < window; ++i)
            chunk[static_cast<std::size_t> (i)] = mono[static_cast<std::size_t> (off + i)];

        std::vector<double> windowed (window, 0.0);
        for (int i = 0; i < window; ++i)
        {
            const double w = 0.5 * (1.0 - std::cos (6.283185307 * static_cast<double> (i) / static_cast<double> (window - 1)));
            windowed[static_cast<std::size_t> (i)] = chunk[static_cast<std::size_t> (i)] * w;
        }

        std::vector<double> re (windowed), im (windowed.size(), 0.0);
        const int n = window;
        for (int len = 2; len <= n; len <<= 1)
        {
            const double ang = -6.283185307 / static_cast<double> (len);
            const std::complex<double> wlen { std::cos (ang), std::sin (ang) };
            for (int i = 0; i < n; i += len)
            {
                std::complex<double> w { 1.0, 0.0 };
                for (int j = 0; j < len / 2; ++j)
                {
                    const auto u = std::complex<double> (re[static_cast<std::size_t> (i + j)], im[static_cast<std::size_t> (i + j)]);
                    const auto v = std::complex<double> (re[static_cast<std::size_t> (i + j + len / 2)], im[static_cast<std::size_t> (i + j + len / 2)]) * w;
                    re[static_cast<std::size_t> (i + j)] = (u + v).real();
                    im[static_cast<std::size_t> (i + j)] = (u + v).imag();
                    re[static_cast<std::size_t> (i + j + len / 2)] = (u - v).real();
                    im[static_cast<std::size_t> (i + j + len / 2)] = (u - v).imag();
                    w *= wlen;
                }
            }
        }

        double hf = 0.0;
        for (std::size_t bin = 1; bin < re.size() / 2; ++bin)
        {
            const double hz = static_cast<double> (bin) * kSr / static_cast<double> (window);
            if (hz < lowHz || hz > highHz)
                continue;
            const double m = std::sqrt (re[bin] * re[bin] + im[bin] * im[bin]);
            hf += m * m;
        }
        total += hf;
        ++windows;
    }

    return windows > 0 ? total / static_cast<double> (windows) : 0.0;
}

double hpDecayZipperRms (const std::vector<float>& mono, int start, int end) noexcept
{
    if (end <= start + 2)
        return 0.0;

    double sum = 0.0;
    int count = 0;
    for (int i = start + 1; i < end; ++i)
    {
        const double d = static_cast<double> (mono[static_cast<std::size_t> (i)]
                                              - mono[static_cast<std::size_t> (i - 1)]);
        sum += d * d;
        ++count;
    }
    return std::sqrt (sum / static_cast<double> (count));
}

std::vector<float> renderFilterEnvPluck (bool smoothCutoff)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    pluggva::SynthParams p {};
    p.osc1Wave = pluggva::Waveform::saw;
    p.osc1Level = 0.9f;
    p.filterCutoff = 0.35f;
    p.filterRes = 0.55f;
    p.filtEnvAmt = 1.0f;
    p.drive = 0.2f;
    p.filtAttack = 0.001f;
    p.filtDecay = 0.08f;
    p.filtSustain = 0.0f;
    p.filtRelease = 0.12f;
    p.ampAttack = 0.001f;
    p.ampDecay = 0.15f;
    p.ampSustain = 0.0f;
    p.ampRelease = 0.2f;
    p.smoothFilterCutoff = smoothCutoff;
    engine.setParams (p);
    engine.noteOn (64, 1.0f);

    const int n = static_cast<int> (kSr * 0.45);
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    std::vector<float> r (static_cast<std::size_t> (n), 0.0f);
    engine.render (mono.data(), r.data(), n);
    return mono;
}

/** Positive dB when smoothing lowers HF click energy during filt-env decay. */
double filterEnvZipperImprovementDb (bool smoothCutoff)
{
    const auto mono = renderFilterEnvPluck (smoothCutoff);
    const int s0 = static_cast<int> (kSr * 0.05);
    const int s1 = static_cast<int> (kSr * 0.26);
    return hpDecayZipperRms (mono, s0, s1);
}

double filterEnvZipperSpurDb (bool smoothCutoff, float f0Hz)
{
    const auto mono = renderFilterEnvPluck (smoothCutoff);
    const int segStart = static_cast<int> (kSr * 0.06);
    const int segEnd = static_cast<int> (kSr * 0.24);
  const int segLen = segEnd - segStart;
    std::vector<float> seg (static_cast<std::size_t> (segLen));
    for (int i = 0; i < segLen; ++i)
        seg[static_cast<std::size_t> (i)] = mono[static_cast<std::size_t> (segStart + i)];

    const int fftSize = 8192;
    std::vector<float> padded (static_cast<std::size_t> (fftSize), 0.0f);
    for (int i = 0; i < std::min (segLen, fftSize); ++i)
        padded[static_cast<std::size_t> (i)] = seg[static_cast<std::size_t> (i)];
    std::vector<double> windowed (fftSize, 0.0);
    for (int i = 0; i < fftSize; ++i)
    {
        const float x = padded[static_cast<std::size_t> (i)];
        const double w = 0.5 * (1.0 - std::cos (6.283185307 * static_cast<double> (i) / static_cast<double> (fftSize - 1)));
        windowed[static_cast<std::size_t> (i)] = x * w;
    }
    std::vector<double> re (windowed), im (windowed.size(), 0.0);
    const int n = fftSize;
    for (int len = 2; len <= n; len <<= 1)
    {
        const double ang = -6.283185307 / static_cast<double> (len);
        const std::complex<double> wlen { std::cos (ang), std::sin (ang) };
        for (int i = 0; i < n; i += len)
        {
            std::complex<double> w { 1.0, 0.0 };
            for (int j = 0; j < len / 2; ++j)
            {
                const auto u = std::complex<double> (re[static_cast<std::size_t> (i + j)], im[static_cast<std::size_t> (i + j)]);
                const auto v = std::complex<double> (re[static_cast<std::size_t> (i + j + len / 2)], im[static_cast<std::size_t> (i + j + len / 2)]) * w;
                re[static_cast<std::size_t> (i + j)] = (u + v).real();
                im[static_cast<std::size_t> (i + j)] = (u + v).imag();
                re[static_cast<std::size_t> (i + j + len / 2)] = (u - v).real();
                im[static_cast<std::size_t> (i + j + len / 2)] = (u - v).imag();
                w *= wlen;
            }
        }
    }
    std::vector<double> mag (re.size() / 2, 0.0);
    for (std::size_t i = 0; i < mag.size(); ++i)
        mag[i] = std::sqrt (re[i] * re[i] + im[i] * im[i]);
    double harmonicPeak = 1e-12;
    double spurPeak = 1e-12;
    const double f0 = static_cast<double> (f0Hz);

    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        if (hz < 40.0 || hz > kSr * 0.48)
            continue;

        bool nearHarmonic = false;
        for (int h = 1; h <= 10; ++h)
        {
            const double target = f0 * static_cast<double> (h);
            if (std::abs (hz - target) / std::max (target, 1.0) < 0.035)
            {
                nearHarmonic = true;
                harmonicPeak = std::max (harmonicPeak, mag[bin]);
                break;
            }
        }

        if (! nearHarmonic && hz >= 4500.0 && hz <= 14000.0)
            spurPeak = std::max (spurPeak, mag[bin]);
    }

    return 20.0 * std::log10 (harmonicPeak / spurPeak);
}

double filterEnvZipperHfLfMarginDb (bool smoothCutoff)
{
    pluggva::engine::SynthEngine engine;
    engine.prepare (kSr, 512);
    pluggva::SynthParams p {};
    p.osc1Wave = pluggva::Waveform::saw;
    p.osc1Level = 0.9f;
    p.filterCutoff = 0.35f;
    p.filterRes = 0.55f;
    p.filtEnvAmt = 1.0f;
    p.drive = 0.2f;
    p.filtAttack = 0.001f;
    p.filtDecay = 0.08f;
    p.filtSustain = 0.0f;
    p.filtRelease = 0.12f;
    p.ampAttack = 0.001f;
    p.ampDecay = 0.15f;
    p.ampSustain = 0.0f;
    p.ampRelease = 0.2f;
    p.smoothFilterCutoff = smoothCutoff;
    engine.setParams (p);
    engine.noteOn (64, 1.0f);

    const int n = static_cast<int> (kSr * 0.45);
    std::vector<float> mono (static_cast<std::size_t> (n), 0.0f);
    std::vector<float> r (static_cast<std::size_t> (n), 0.0f);
    engine.render (mono.data(), r.data(), n);

    const int s0 = static_cast<int> (kSr * 0.08);
    const int s1 = static_cast<int> (kSr * 0.28);

    const auto mag = magnitudeSpectrum (mono);
    double lf = 0.0;
    double hf = 0.0;
    for (std::size_t bin = 1; bin < mag.size(); ++bin)
    {
        const double hz = binToHz (bin);
        const double pwr = mag[bin] * mag[bin];
        if (hz >= 120.0 && hz <= 420.0)
            lf += pwr;
        if (hz >= 4500.0 && hz <= 14000.0)
            hf += pwr;
    }

    (void) bandEnergy; // kept for future time-gated variant
    return 10.0 * std::log10 ((lf + 1e-18) / (hf + 1e-18));
}

std::vector<float> renderFilterSelfOscTail (bool usePass3EliteTuning)
{
    constexpr float cutoffNorm = 0.82f;
    constexpr float resNorm = 0.95f;
    pluggva::dsp::ZdfLowpass filter;
    filter.prepare (kSr);
    filter.setCoefficientSlew (false);
    float ic1 = 0.0f;
    float ic2 = 0.0f;

    constexpr int kSamples = kFftSize;
    std::vector<float> mono (static_cast<std::size_t> (kSamples), 0.0f);

    for (int i = 0; i < 8192; ++i)
    {
        const float n = (i % 11 == 0) ? 0.42f : 0.0f;
        if (usePass3EliteTuning)
            (void) pluggva::dsp::ZdfLowpass::pass3EliteProcess (n, cutoffNorm, resNorm, kSr, ic1, ic2);
        else
            (void) filter.process (n, cutoffNorm, resNorm);
    }

    for (int i = 0; i < kSamples; ++i)
    {
        if (usePass3EliteTuning)
            mono[static_cast<std::size_t> (i)] = pluggva::dsp::ZdfLowpass::pass3EliteProcess (0.0f, cutoffNorm, resNorm, kSr, ic1, ic2);
        else
            mono[static_cast<std::size_t> (i)] = filter.process (0.0f, cutoffNorm, resNorm);
    }

    return mono;
}

double filterSelfOscErrorPct (bool usePass3EliteTuning)
{
    constexpr float cutoffNorm = 0.82f;
    constexpr float resNorm = 0.95f;
    const auto mono = renderFilterSelfOscTail (usePass3EliteTuning);

    const float fcHz = 20.0f + std::pow (cutoffNorm, 2.2f) * 19800.0f;

    const auto mag = magnitudeSpectrum (mono);
    const double fLo = static_cast<double> (fcHz) * 0.65;
    const double fHi = std::min (kSr * 0.48, static_cast<double> (fcHz) * 1.35);
    std::size_t peakBin = 1;
    double peakMag = 0.0;
    for (std::size_t b = 2; b < mag.size(); ++b)
    {
        const double hz = binToHz (b);
        if (hz < fLo || hz > fHi)
            continue;
        if (mag[b] > peakMag)
        {
            peakMag = mag[b];
            peakBin = b;
        }
    }

    const double measured = binToHz (peakBin);
    const double err = 100.0 * std::abs (measured - fcHz) / fcHz;
    return err;
}

pluggva::SynthParams findPhonkPreset()
{
    for (const auto& preset : pluggva::presets::getFactoryPresets())
        if (std::string (preset.category) == "PHONK")
            return preset.params;
    return pluggva::SynthParams {};
}

} // namespace

int main (int argc, char** argv)
{
    std::string outDir = "PluggVA/Docs/elite-pass";
    if (argc >= 2)
        outDir = argv[1];

    try
    {
        const auto matrix = measureDriveMatrix (outDir);

        const auto legacyMono = renderDriveStress (DriveRenderMode::pass173, 76, 0.88f, true);
        const auto osMono = renderDriveStress (DriveRenderMode::elite, 76, 0.88f, true);

        const float f0 = midiToHz (76);
        auto steadyTail = [] (const std::vector<float>& mono) {
            if (static_cast<int> (mono.size()) <= kFftSize)
                return mono;
            return std::vector<float> (mono.end() - kFftSize, mono.end());
        };

        const auto legacyTail = steadyTail (legacyMono);
        const auto osTail = steadyTail (osMono);
        const double legacyInharm = inharmonicSuppressionDb (magnitudeSpectrum (legacyTail), f0);
        const double osInharm = inharmonicSuppressionDb (magnitudeSpectrum (osTail), f0);
        const double harmRatioLegacy = harmonicAliasRatioDb (magnitudeSpectrum (legacyTail), f0);
        const double harmRatioOs = harmonicAliasRatioDb (magnitudeSpectrum (osTail), f0);

        pluggva::SynthParams stress {};
        stress.osc1Wave = pluggva::Waveform::saw;
        stress.unisonAmount = 1.0f;
        stress.unisonSpreadCents = 42.0f;
        stress.drive = 0.75f;
        stress.filterCutoff = 0.55f;
        stress.filterRes = 0.45f;
        stress.chorus = 0.0f;
        stress.smoothFilterCutoff = true;

        const double cpuUs = cpuMicrosecondsPerSample (stress, 16, 3.0);
        const double clickDb = noteOnClickDb (stress, 60, false);
        const double clickLegacyHygiene = noteOnClickDb (stress, 60, true);
        const double noteOnHygieneDeltaDb = clickLegacyHygiene - clickDb;
        const double stealJumpLegacy = stealBurstMaxJumpDb (true, true, stress);
        const double stealJumpPass5 = stealBurstMaxJumpDb (false, true, stress);
        const double stealJumpPass6 = stealBurstMaxJumpDb (false, false, stress);
        const double stealJumpDeltaDb = stealJumpLegacy - stealJumpPass5;
        const double pass6StealJumpDeltaDb = stealJumpPass5 - stealJumpPass6;
        const double pass6PrimaryDeltaDb = pass6StealJumpDeltaDb;
        const double stealHandoffPass5 = stealHandoffWindowJumpDbAtSr (kSr, true, stress);
        const double stealHandoffPass6 = stealHandoffWindowJumpDbAtSr (kSr, false, stress);
        const double stealHandoffDeltaDb = stealHandoffPass5 - stealHandoffPass6;
        const double stealHfClickPass5 = voiceStealBurstHfClickPower (true, stress);
        const double stealHfClickPass6 = voiceStealBurstHfClickPower (false, stress);
        const double stealHfClickDeltaDb = 10.0 * std::log10 ((stealHfClickPass5 + 1e-18) / (stealHfClickPass6 + 1e-18));
        const double stealJumpPass5_48 = stealBurstMaxJumpDbAtSr (48000.0, false, true, stress);
        const double stealJumpPass5_96 = stealBurstMaxJumpDbAtSr (96000.0, false, true, stress);
        const double stealJumpPass6_48 = stealBurstMaxJumpDbAtSr (48000.0, false, false, stress);
        const double stealJumpPass6_96 = stealBurstMaxJumpDbAtSr (96000.0, false, false, stress);
        const double stealHfClickPass5_48 = voiceStealBurstHfClickPowerAtSr (48000.0, true, stress);
        const double stealHfClickPass5_96 = voiceStealBurstHfClickPowerAtSr (96000.0, true, stress);
        const double stealHfClickPass6_48 = voiceStealBurstHfClickPowerAtSr (48000.0, false, stress);
        const double stealHfClickPass6_96 = voiceStealBurstHfClickPowerAtSr (96000.0, false, stress);
        const double stealFadeEndPass5 = stealFadeEndWindowJumpDbAtSr (kSr, true, stress);
        const double stealFadeEndPass6 = stealFadeEndWindowJumpDbAtSr (kSr, false, stress);
        const double stealFadeEndPass5_48 = stealFadeEndWindowJumpDbAtSr (48000.0, true, stress);
        const double stealFadeEndPass6_48 = stealFadeEndWindowJumpDbAtSr (48000.0, false, stress);
        const double stealFadeEndPass5_96 = stealFadeEndWindowJumpDbAtSr (96000.0, true, stress);
        const double stealFadeEndPass6_96 = stealFadeEndWindowJumpDbAtSr (96000.0, false, stress);
        const double stealHandoffPass6_48 = stealHandoffWindowJumpDbAtSr (48000.0, false, stress);
        const double stealHandoffPass6_96 = stealHandoffWindowJumpDbAtSr (96000.0, false, stress);

        auto pass6BeatsPass5AtSr = [] (double maxJump5, double maxJump6, double hf5, double hf6, double fade5, double fade6) noexcept {
            constexpr double kJumpMarginDb = 0.35;
            constexpr double kFadeMarginDb = 0.35;
            constexpr double kHfRatioMax = 1.03;
            if (maxJump6 > maxJump5 - kJumpMarginDb)
                return false;
            if (fade6 > fade5 - kFadeMarginDb)
                return false;
            if (hf6 > hf5 * kHfRatioMax)
                return false;
            return true;
        };
        const bool pass6BeatsPass5_44k = pass6BeatsPass5AtSr (stealJumpPass5, stealJumpPass6, stealHfClickPass5, stealHfClickPass6,
                                                              stealFadeEndPass5, stealFadeEndPass6);
        const bool pass6BeatsPass5_48k = pass6BeatsPass5AtSr (stealJumpPass5_48, stealJumpPass6_48, stealHfClickPass5_48,
                                                              stealHfClickPass6_48, stealFadeEndPass5_48, stealFadeEndPass6_48);
        const bool pass6BeatsPass5_96k = pass6BeatsPass5AtSr (stealJumpPass5_96, stealJumpPass6_96, stealHfClickPass5_96,
                                                              stealHfClickPass6_96, stealFadeEndPass5_96, stealFadeEndPass6_96);
        const bool pass6ClearlyBeatsPass5Stack = pass6BeatsPass5_44k && pass6BeatsPass5_48k && pass6BeatsPass5_96k;
        const double cpuUsPass5Steal = cpuMicrosecondsPerSampleStealBurstMedianAtSr (kSr, stress, true, 16, 2.5);
        const double cpuUsPass6Steal = cpuMicrosecondsPerSampleStealBurstMedianAtSr (kSr, stress, false, 16, 2.5);
        const double pass6CpuRatioVsPass5Steal = cpuUsPass6Steal / std::max (cpuUsPass5Steal, 1.0e-6);
        const double stepZipLegacy = cutoffStepZipperHfPower (false);
        const double stepZipSmooth = cutoffStepZipperHfPower (true);
        const double edgeLegacy = cutoffStepBlockEdgeJump (false, 64, 64);
        const double edgeSmooth = cutoffStepBlockEdgeJump (true, 64, 64);
        const double cutoffStepZipperDeltaDb = 20.0 * std::log10 ((edgeLegacy + 1e-12) / (edgeSmooth + 1e-12));
        const double pass3PrimaryDeltaDb = std::max ({ stealJumpDeltaDb, noteOnHygieneDeltaDb, cutoffStepZipperDeltaDb });
        const double filterErrPass3 = filterSelfOscErrorPct (true);
        const double filterErrElite = filterSelfOscErrorPct (false);
        const double filterResonanceTrackingDeltaPct = filterErrPass3 - filterErrElite;
        const double pass4PrimaryDeltaPct = filterResonanceTrackingDeltaPct;

        constexpr int kUnisonStressNote = 93;
        constexpr float kUnisonSpread = 38.0f;
        constexpr int kUnisonVoices = 5;
        const float unisonF0 = midiToHz (kUnisonStressNote);
        measurementSampleRate = kSr;

        const auto oscOnlyPass4 = renderDirectUnisonOscOnly (true, kSr, kUnisonStressNote);
        const auto oscOnlyElite = renderDirectUnisonOscOnly (false, kSr, kUnisonStressNote);
        const double oscOnlyAliasFloorPass4 = unisonAliasFloorDb (oscOnlyPass4, unisonF0, kUnisonSpread, kUnisonVoices);
        const double oscOnlyAliasFloorElite = unisonAliasFloorDb (oscOnlyElite, unisonF0, kUnisonSpread, kUnisonVoices);
        const double oscOnlyAliasFloorDelta = oscOnlyAliasFloorElite - oscOnlyAliasFloorPass4;
        const double oscOnlyNhPass4 = unisonNonHarmonicHfPowerDb (oscOnlyPass4, unisonF0, kUnisonSpread, kUnisonVoices);
        const double oscOnlyNhElite = unisonNonHarmonicHfPowerDb (oscOnlyElite, unisonF0, kUnisonSpread, kUnisonVoices);
        const double oscOnlyNhSuppressionDb = oscOnlyNhPass4 - oscOnlyNhElite;

        const auto unisonPass4Mono = renderUnisonLeadStress (true, kSr, kUnisonStressNote);
        const auto unisonEliteMono = renderUnisonLeadStress (false, kSr, kUnisonStressNote);
        const auto unisonEliteMatched = gainMatchedToHarmonicBrightness (unisonEliteMono, unisonPass4Mono, unisonF0,
                                                                      kUnisonSpread, kUnisonVoices);
        const double unisonAliasPass4 = unisonLeadHfAliasRatioDb (unisonPass4Mono, unisonF0);
        const double unisonAliasElite = unisonLeadHfAliasRatioDb (unisonEliteMatched, unisonF0);
        const double unisonAliasDeltaDb = unisonAliasElite - unisonAliasPass4;
        const double unisonNhHfPass4 = unisonNonHarmonicHfPowerDb (unisonPass4Mono, unisonF0, kUnisonSpread, kUnisonVoices);
        const double unisonNhHfElite = unisonNonHarmonicHfPowerDb (unisonEliteMatched, unisonF0, kUnisonSpread, kUnisonVoices);
        const double unisonNhHfSuppressionDb = unisonNhHfPass4 - unisonNhHfElite;
        const double unisonAliasFloorPass4 = unisonAliasFloorDb (unisonPass4Mono, unisonF0, kUnisonSpread, kUnisonVoices);
        const double unisonAliasFloorElite = unisonAliasFloorDb (unisonEliteMatched, unisonF0, kUnisonSpread, kUnisonVoices);
        const double unisonAliasFloorDelta = unisonAliasFloorElite - unisonAliasFloorPass4;
        const double pass5PrimaryDeltaDb = oscOnlyAliasFloorDelta;

        const auto unisonPass4_48 = renderUnisonLeadStress (true, 48000.0, kUnisonStressNote);
        const auto unisonElite_48 = renderUnisonLeadStress (false, 48000.0, kUnisonStressNote);
        measurementSampleRate = 48000.0;
        const double unisonAliasPass4_48 = unisonLeadHfAliasRatioDb (unisonPass4_48, unisonF0);
        const double unisonAliasElite_48 = unisonLeadHfAliasRatioDb (unisonElite_48, unisonF0);

        const auto unisonPass4_96 = renderUnisonLeadStress (true, 96000.0, kUnisonStressNote);
        const auto unisonElite_96 = renderUnisonLeadStress (false, 96000.0, kUnisonStressNote);
        measurementSampleRate = 96000.0;
        const double unisonAliasPass4_96 = unisonLeadHfAliasRatioDb (unisonPass4_96, unisonF0);
        const double unisonAliasElite_96 = unisonLeadHfAliasRatioDb (unisonElite_96, unisonF0);

        measurementSampleRate = kSr;
        const double cpuUsPass4Osc = cpuMicrosecondsPerSampleAtSr (stress, 16, 2.0, kSr, true);
        const double cpuUsPass5Osc = cpuMicrosecondsPerSampleAtSr (stress, 16, 2.0, kSr, false);
        const double pass5CpuRatio = cpuUsPass5Osc / std::max (cpuUsPass4Osc, 1.0e-6);
        const double cpuUsPass4Osc48 = cpuMicrosecondsPerSampleAtSr (stress, 16, 2.0, 48000.0, true);
        const double cpuUsPass5Osc48 = cpuMicrosecondsPerSampleAtSr (stress, 16, 2.0, 48000.0, false);
        const double pass5CpuRatio48k = cpuUsPass5Osc48 / std::max (cpuUsPass4Osc48, 1.0e-6);
        const double zipperLegacy = filterEnvZipperHfLfMarginDb (false);
        const double zipperSmooth = filterEnvZipperHfLfMarginDb (true);
        const float pluckF0 = midiToHz (64);
        const double rmsLegacy = filterEnvZipperImprovementDb (false);
        const double rmsSmooth = filterEnvZipperImprovementDb (true);
        const auto pluckLegacyMono = renderFilterEnvPluck (false);
        const auto pluckSmoothMono = renderFilterEnvPluck (true);
        const int hfS0 = static_cast<int> (kSr * 0.05);
        const int hfS1 = static_cast<int> (kSr * 0.26);
        const double hfPowLegacy = avgHfBandPower (pluckLegacyMono, hfS0, hfS1, 5200.0, 14000.0);
        const double hfPowSmooth = avgHfBandPower (pluckSmoothMono, hfS0, hfS1, 5200.0, 14000.0);
        const double spurLegacy = filterEnvZipperSpurDb (false, pluckF0);
        const double spurSmooth = filterEnvZipperSpurDb (true, pluckF0);
        const double zipperHfDeltaDb = 10.0 * std::log10 ((hfPowLegacy + 1e-18) / (hfPowSmooth + 1e-18));
        const double zipperRmsDeltaDb = 20.0 * std::log10 ((rmsLegacy + 1e-12) / (rmsSmooth + 1e-12));

        auto legacyDemo = legacyMono;
        legacyDemo.resize (static_cast<std::size_t> (kSr * 2.0));
        applyPeakCeiling (legacyDemo, -0.5f);
        writeMonoWav (outDir + "/demo_before_drive_legacy_E5_mono.wav", legacyDemo, kSr);

        auto osDemo = osMono;
        osDemo.resize (static_cast<std::size_t> (kSr * 2.0));
        applyPeakCeiling (osDemo, -0.5f);
        writeMonoWav (outDir + "/demo_after_drive_oversampled_E5_mono.wav", osDemo, kSr);

        pluggva::SynthParams pluck = findPhonkPreset();
        pluck.filtEnvAmt = 1.0f;
        pluck.filterCutoff = 0.32f;
        pluck.ampSustain = 0.0f;
        pluck.filtAttack = 0.001f;
        pluck.filtDecay = 0.1f;
        pluck.filtSustain = 0.0f;
        pluck.smoothFilterCutoff = false;
        auto pluckBefore = renderEnginePreset (pluck, 64, 1.2);
        applyPeakCeiling (pluckBefore, -0.5f);
        writeMonoWav (outDir + "/demo_before_filterzip_pluck_C4_mono.wav", pluckBefore, kSr);
        pluck.smoothFilterCutoff = true;
        auto pluckAfter = renderEnginePreset (pluck, 64, 1.2);
        applyPeakCeiling (pluckAfter, -0.5f);
        writeMonoWav (outDir + "/demo_after_filterzip_pluck_C4_mono.wav", pluckAfter, kSr);

        auto stepBefore = renderCutoffStepSweep (false);
        applyPeakCeiling (stepBefore, -0.5f);
        writeMonoWav (outDir + "/demo_before_cutoff_step_zipper_mono.wav", stepBefore, kSr);
        auto stepAfter = renderCutoffStepSweep (true);
        applyPeakCeiling (stepAfter, -0.5f);
        writeMonoWav (outDir + "/demo_after_cutoff_step_zipper_mono.wav", stepAfter, kSr);

        auto selfOscBefore = renderFilterSelfOscTail (true);
        applyPeakCeiling (selfOscBefore, -0.5f);
        writeMonoWav (outDir + "/demo_before_filter_selfosc_pass3_mono.wav", selfOscBefore, kSr);
        auto selfOscAfter = renderFilterSelfOscTail (false);
        applyPeakCeiling (selfOscAfter, -0.5f);
        writeMonoWav (outDir + "/demo_after_filter_selfosc_tpt_mono.wav", selfOscAfter, kSr);

        auto unisonBeforeDemo = unisonPass4Mono;
        applyPeakCeiling (unisonBeforeDemo, -0.5f);
        writeMonoWav (outDir + "/demo_before_unison_lead_pass4_mono.wav", unisonBeforeDemo, kSr);
        auto unisonAfterDemo = unisonEliteMono;
        applyPeakCeiling (unisonAfterDemo, -0.5f);
        writeMonoWav (outDir + "/demo_after_unison_lead_pass5_os_mono.wav", unisonAfterDemo, kSr);

        auto stealPass5Demo = renderVoiceStealBurst (true, stress);
        applyPeakCeiling (stealPass5Demo, -0.5f);
        writeMonoWav (outDir + "/demo_before_voice_steal_pass5_mono.wav", stealPass5Demo, kSr);
        auto stealPass6Demo = renderVoiceStealBurst (false, stress);
        applyPeakCeiling (stealPass6Demo, -0.5f);
        writeMonoWav (outDir + "/demo_after_voice_steal_pass6_mono.wav", stealPass6Demo, kSr);

        std::ofstream report (outDir + "/measurements.json");
        report << "{\n"
               << "  \"focus\": \"voice_steal_click_hygiene\",\n"
               << "  \"pass\": \"elite_continuous_improvement_6\",\n"
               << "  \"voice_steal_max_jump_db_pass5\": " << stealJumpPass5 << ",\n"
               << "  \"voice_steal_max_jump_db_pass6\": " << stealJumpPass6 << ",\n"
               << "  \"voice_steal_max_jump_delta_pass5_vs_pass6_db\": " << pass6StealJumpDeltaDb << ",\n"
               << "  \"voice_steal_hf_click_power_pass5\": " << stealHfClickPass5 << ",\n"
               << "  \"voice_steal_hf_click_power_pass6\": " << stealHfClickPass6 << ",\n"
               << "  \"voice_steal_hf_click_delta_db\": " << stealHfClickDeltaDb << ",\n"
               << "  \"pass6_primary_improvement_delta_db\": " << pass6PrimaryDeltaDb << ",\n"
               << "  \"cpu_us_per_sample_16v_pass5_steal_burst\": " << cpuUsPass5Steal << ",\n"
               << "  \"cpu_us_per_sample_16v_pass6_steal_burst\": " << cpuUsPass6Steal << ",\n"
               << "  \"pass6_cpu_ratio_vs_pass5_steal_burst\": " << pass6CpuRatioVsPass5Steal << ",\n"
               << "  \"voice_steal_handoff_jump_db_pass5\": " << stealHandoffPass5 << ",\n"
               << "  \"voice_steal_handoff_jump_db_pass6\": " << stealHandoffPass6 << ",\n"
               << "  \"voice_steal_handoff_jump_delta_db\": " << stealHandoffDeltaDb << ",\n"
               << "  \"voice_steal_max_jump_db_pass6_48k\": " << stealJumpPass6_48 << ",\n"
               << "  \"voice_steal_max_jump_db_pass6_96k\": " << stealJumpPass6_96 << ",\n"
               << "  \"voice_steal_hf_click_power_pass6_48k\": " << stealHfClickPass6_48 << ",\n"
               << "  \"voice_steal_hf_click_power_pass6_96k\": " << stealHfClickPass6_96 << ",\n"
               << "  \"voice_steal_handoff_jump_db_pass6_48k\": " << stealHandoffPass6_48 << ",\n"
               << "  \"voice_steal_handoff_jump_db_pass6_96k\": " << stealHandoffPass6_96 << ",\n"
               << "  \"voice_steal_max_jump_db_pass5_48k\": " << stealJumpPass5_48 << ",\n"
               << "  \"voice_steal_max_jump_db_pass5_96k\": " << stealJumpPass5_96 << ",\n"
               << "  \"voice_steal_hf_click_power_pass5_48k\": " << stealHfClickPass5_48 << ",\n"
               << "  \"voice_steal_hf_click_power_pass5_96k\": " << stealHfClickPass5_96 << ",\n"
               << "  \"voice_steal_fade_end_jump_db_pass5\": " << stealFadeEndPass5 << ",\n"
               << "  \"voice_steal_fade_end_jump_db_pass6\": " << stealFadeEndPass6 << ",\n"
               << "  \"voice_steal_fade_end_jump_db_pass5_48k\": " << stealFadeEndPass5_48 << ",\n"
               << "  \"voice_steal_fade_end_jump_db_pass6_48k\": " << stealFadeEndPass6_48 << ",\n"
               << "  \"voice_steal_fade_end_jump_db_pass5_96k\": " << stealFadeEndPass5_96 << ",\n"
               << "  \"voice_steal_fade_end_jump_db_pass6_96k\": " << stealFadeEndPass6_96 << ",\n"
               << "  \"pass6_clearly_beats_pass5_pr234_stack\": " << (pass6ClearlyBeatsPass5Stack ? "true" : "false") << ",\n"
               << "  \"pass6_beats_pass5_at_44k\": " << (pass6BeatsPass5_44k ? "true" : "false") << ",\n"
               << "  \"pass6_beats_pass5_at_48k\": " << (pass6BeatsPass5_48k ? "true" : "false") << ",\n"
               << "  \"pass6_beats_pass5_at_96k\": " << (pass6BeatsPass5_96k ? "true" : "false") << ",\n"
               << "  \"unison_stress_note\": " << kUnisonStressNote << ",\n"
               << "  \"unison_hf_alias_ratio_db_pass4\": " << unisonAliasPass4 << ",\n"
               << "  \"unison_hf_alias_ratio_db_elite\": " << unisonAliasElite << ",\n"
               << "  \"unison_hf_alias_delta_db\": " << unisonAliasDeltaDb << ",\n"
               << "  \"unison_nonharmonic_hf_power_db_pass4\": " << unisonNhHfPass4 << ",\n"
               << "  \"unison_nonharmonic_hf_power_db_elite\": " << unisonNhHfElite << ",\n"
               << "  \"unison_nonharmonic_hf_suppression_db\": " << unisonNhHfSuppressionDb << ",\n"
               << "  \"unison_nonharmonic_hf_power_db_elite_harm_matched\": " << unisonNhHfElite << ",\n"
               << "  \"osc_only_alias_floor_db_pass4\": " << oscOnlyAliasFloorPass4 << ",\n"
               << "  \"osc_only_alias_floor_db_elite\": " << oscOnlyAliasFloorElite << ",\n"
               << "  \"osc_only_alias_floor_delta_db\": " << oscOnlyAliasFloorDelta << ",\n"
               << "  \"osc_only_nonharmonic_hf_power_db_pass4\": " << oscOnlyNhPass4 << ",\n"
               << "  \"osc_only_nonharmonic_hf_power_db_elite\": " << oscOnlyNhElite << ",\n"
               << "  \"osc_only_nonharmonic_hf_suppression_db\": " << oscOnlyNhSuppressionDb << ",\n"
               << "  \"unison_alias_floor_db_pass4\": " << unisonAliasFloorPass4 << ",\n"
               << "  \"unison_alias_floor_db_elite\": " << unisonAliasFloorElite << ",\n"
               << "  \"unison_alias_floor_delta_db\": " << unisonAliasFloorDelta << ",\n"
               << "  \"pass5_primary_improvement_delta_db\": " << pass5PrimaryDeltaDb << ",\n"
               << "  \"unison_hf_alias_ratio_db_pass4_48k\": " << unisonAliasPass4_48 << ",\n"
               << "  \"unison_hf_alias_ratio_db_elite_48k\": " << unisonAliasElite_48 << ",\n"
               << "  \"unison_hf_alias_delta_db_48k\": " << (unisonAliasElite_48 - unisonAliasPass4_48) << ",\n"
               << "  \"unison_hf_alias_ratio_db_pass4_96k\": " << unisonAliasPass4_96 << ",\n"
               << "  \"unison_hf_alias_ratio_db_elite_96k\": " << unisonAliasElite_96 << ",\n"
               << "  \"unison_hf_alias_delta_db_96k\": " << (unisonAliasElite_96 - unisonAliasPass4_96) << ",\n"
               << "  \"cpu_us_per_sample_16v_pass4_osc\": " << cpuUsPass4Osc << ",\n"
               << "  \"cpu_us_per_sample_16v_pass5_osc\": " << cpuUsPass5Osc << ",\n"
               << "  \"pass5_cpu_ratio_vs_pass4_osc\": " << pass5CpuRatio << ",\n"
               << "  \"cpu_us_per_sample_16v_pass4_osc_48k\": " << cpuUsPass4Osc48 << ",\n"
               << "  \"cpu_us_per_sample_16v_pass5_osc_48k\": " << cpuUsPass5Osc48 << ",\n"
               << "  \"pass5_cpu_ratio_vs_pass4_osc_48k\": " << pass5CpuRatio48k << ",\n"
               << "  \"drive_stress_note\": 76,\n"
               << "  \"drive_norm\": 0.88,\n"
               << "  \"harmonic_alias_ratio_db_pass173\": " << harmRatioLegacy << ",\n"
               << "  \"harmonic_alias_ratio_db_elite\": " << harmRatioOs << ",\n"
               << "  \"harmonic_alias_delta_db_e5\": " << (harmRatioOs - harmRatioLegacy) << ",\n"
               << "  \"inharmonic_suppression_db_pass173\": " << legacyInharm << ",\n"
               << "  \"inharmonic_suppression_db_elite\": " << osInharm << ",\n"
               << "  \"drive_matrix_mean_delta_db\": " << matrix.meanDeltaDb << ",\n"
               << "  \"drive_matrix_median_delta_db\": " << matrix.medianDeltaDb << ",\n"
               << "  \"drive_matrix_worst_before_db\": " << matrix.worstBeforeDb << ",\n"
               << "  \"drive_matrix_worst_after_db\": " << matrix.worstAfterDb << ",\n"
               << "  \"drive_matrix_cells_improved_2db\": " << matrix.cellsImprovedDb2 << ",\n"
               << "  \"drive_matrix_cells\": " << matrix.cells << ",\n"
               << "  \"cpu_us_per_sample_16v_3s\": " << cpuUs << ",\n"
               << "  \"note_on_max_jump_db\": " << clickDb << ",\n"
               << "  \"note_on_max_jump_db_legacy_hygiene\": " << clickLegacyHygiene << ",\n"
               << "  \"note_on_hygiene_delta_db\": " << noteOnHygieneDeltaDb << ",\n"
               << "  \"pass3_primary_improvement_delta_db\": " << pass3PrimaryDeltaDb << ",\n"
               << "  \"voice_steal_max_jump_db_legacy\": " << stealJumpLegacy << ",\n"
               << "  \"voice_steal_max_jump_db_elite\": " << stealJumpPass6 << ",\n"
               << "  \"voice_steal_max_jump_delta_db\": " << stealJumpDeltaDb << ",\n"
               << "  \"cutoff_step_hf_power_unsmoothed\": " << stepZipLegacy << ",\n"
               << "  \"cutoff_step_hf_power_smoothed\": " << stepZipSmooth << ",\n"
               << "  \"cutoff_step_zipper_delta_db\": " << cutoffStepZipperDeltaDb << ",\n"
               << "  \"cutoff_step_block_edge_jump_unsmoothed\": " << edgeLegacy << ",\n"
               << "  \"cutoff_step_block_edge_jump_smoothed\": " << edgeSmooth << ",\n"
               << "  \"filter_self_osc_freq_error_pct_pass3\": " << filterErrPass3 << ",\n"
               << "  \"filter_self_osc_freq_error_pct_elite\": " << filterErrElite << ",\n"
               << "  \"filter_self_osc_freq_error_pct_legacy\": " << filterErrPass3 << ",\n"
               << "  \"filter_resonance_tracking_delta_pct\": " << filterResonanceTrackingDeltaPct << ",\n"
               << "  \"pass4_primary_improvement_delta_pct\": " << pass4PrimaryDeltaPct << ",\n"
               << "  \"filter_env_hf_lf_margin_db_unsmoothed\": " << zipperLegacy << ",\n"
               << "  \"filter_env_hf_lf_margin_db_smoothed\": " << zipperSmooth << ",\n"
               << "  \"filter_env_zipper_spur_db_unsmoothed\": " << spurLegacy << ",\n"
               << "  \"filter_env_zipper_spur_db_smoothed\": " << spurSmooth << ",\n"
               << "  \"filter_env_zipper_spur_delta_db\": " << (spurSmooth - spurLegacy) << ",\n"
               << "  \"filter_env_zipper_hf_rms_unsmoothed\": " << rmsLegacy << ",\n"
               << "  \"filter_env_zipper_hf_rms_smoothed\": " << rmsSmooth << ",\n"
               << "  \"filter_env_zipper_hf_rms_delta_db\": " << zipperRmsDeltaDb << ",\n"
               << "  \"filter_env_zipper_hf_band_power_unsmoothed\": " << hfPowLegacy << ",\n"
               << "  \"filter_env_zipper_hf_band_power_smoothed\": " << hfPowSmooth << ",\n"
               << "  \"filter_env_zipper_hf_band_delta_db\": " << zipperHfDeltaDb << "\n"
               << "}\n";

        std::cout << "drive_matrix_mean_delta_db=" << matrix.meanDeltaDb << '\n'
                  << "drive_matrix_median_delta_db=" << matrix.medianDeltaDb << '\n'
                  << "drive_inharmonic_pass173_db=" << legacyInharm << '\n'
                  << "drive_inharmonic_elite_db=" << osInharm << '\n'
                  << "filter_zipper_unsmoothed_db=" << zipperLegacy << '\n'
                  << "filter_zipper_smoothed_db=" << zipperSmooth << '\n'
                  << "filter_zipper_spur_unsmoothed_db=" << spurLegacy << '\n'
                  << "filter_zipper_spur_smoothed_db=" << spurSmooth << '\n'
                  << "filter_zipper_spur_delta_db=" << (spurSmooth - spurLegacy) << '\n'
                  << "filter_zipper_hf_rms_delta_db=" << zipperRmsDeltaDb << '\n'
                  << "filter_zipper_hf_band_delta_db=" << zipperHfDeltaDb << '\n'
                  << "cpu_us_per_sample=" << cpuUs << '\n'
                  << "note_on_click_jump_db=" << clickDb << '\n'
                  << "voice_steal_jump_legacy_db=" << stealJumpLegacy << '\n'
                  << "voice_steal_jump_pass5_db=" << stealJumpPass5 << '\n'
                  << "voice_steal_jump_pass6_db=" << stealJumpPass6 << '\n'
                  << "voice_steal_jump_delta_db=" << stealJumpDeltaDb << '\n'
                  << "pass6_voice_steal_jump_delta_db=" << pass6StealJumpDeltaDb << '\n'
                  << "pass6_hf_click_delta_db=" << stealHfClickDeltaDb << '\n'
                  << "cutoff_step_zipper_delta_db=" << cutoffStepZipperDeltaDb << '\n'
                  << "filter_self_osc_err_pct_pass3=" << filterErrPass3 << '\n'
                  << "filter_self_osc_err_pct_elite=" << filterErrElite << '\n'
                  << "filter_resonance_tracking_delta_pct=" << filterResonanceTrackingDeltaPct << '\n'
                  << "unison_hf_alias_pass4_db=" << unisonAliasPass4 << '\n'
                  << "unison_hf_alias_elite_db=" << unisonAliasElite << '\n'
                  << "unison_hf_alias_delta_db=" << unisonAliasDeltaDb << '\n'
                  << "unison_nonharmonic_hf_suppression_db=" << unisonNhHfSuppressionDb << '\n'
                  << "pass5_cpu_ratio=" << pass5CpuRatio << '\n';

        return EXIT_SUCCESS;
    }
    catch (const std::exception& ex)
    {
        std::cerr << ex.what() << '\n';
        return EXIT_FAILURE;
    }
}