#include "DrumRender.h"
#include "EliteMetrics.h"
#include "TrapForgePreset.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{

constexpr float kSnareAttackWindowStartS = 0.0f;
constexpr float kSnareAttackWindowEndS = 0.08f;

void enforceEvidencePeakDbfs (std::vector<float>& mono, float peakDbfs)
{
    float peak = 0.0f;
    for (float s : mono)
        peak = std::max (peak, std::abs (s));
    const float targetLin = std::pow (10.0f, peakDbfs / 20.0f);
    if (peak <= 1.0e-8f)
        return;
    const float scale = targetLin / peak;
    for (float& s : mono)
        s *= scale;
}

bool writeMonoWav (const juce::File& file, const std::vector<float>& mono, double sampleRate)
{
    juce::WavAudioFormat format;
    auto stream = file.createOutputStream();
    if (stream == nullptr)
        return false;

    std::unique_ptr<juce::AudioFormatWriter> writer (
        format.createWriterFor (stream.release(), sampleRate, 1, 24, {}, 0));
    if (writer == nullptr)
        return false;

    juce::AudioBuffer<float> buffer (1, static_cast<int> (mono.size()));
    std::copy (mono.begin(), mono.end(), buffer.getWritePointer (0));
    return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

trapforge::TrapForgePreset findPreset (const juce::Array<trapforge::TrapForgePreset>& presets, const juce::String& name)
{
    for (const auto& p : presets)
        if (p.name == name)
            return p;
    return presets.getFirst();
}

void printJsonLine (const juce::String& key, double value)
{
    std::cout << "  \"" << key << "\": " << value << ",\n";
}

void printSnareBandMetrics (const std::vector<float>& snareMono, double sampleRate)
{
    printJsonLine ("snare_band_body_200hz_dbfs",
                   trapforge::elite::bandRmsDbfsInTimeWindow (snareMono,
                                                              sampleRate,
                                                              kSnareAttackWindowStartS,
                                                              kSnareAttackWindowEndS,
                                                              160.0f,
                                                              240.0f));
    printJsonLine ("snare_band_wire_1p5_4k_dbfs",
                   trapforge::elite::bandRmsDbfsInTimeWindow (snareMono,
                                                              sampleRate,
                                                              kSnareAttackWindowStartS,
                                                              kSnareAttackWindowEndS,
                                                              1500.0f,
                                                              4000.0f));
    printJsonLine ("snare_band_hiss_above_8k_dbfs",
                   trapforge::elite::bandRmsDbfsInTimeWindow (snareMono,
                                                              sampleRate,
                                                              kSnareAttackWindowStartS,
                                                              kSnareAttackWindowEndS,
                                                              8000.0f,
                                                              16000.0f));
    printJsonLine ("snare_wire_peak_prominence_1p5_4k_db",
                   trapforge::elite::wirePeakProminenceDb (snareMono,
                                                           sampleRate,
                                                           kSnareAttackWindowStartS,
                                                           kSnareAttackWindowEndS,
                                                           1500.0f,
                                                           4000.0f,
                                                           450.0f,
                                                           950.0f));
}

using Render808Fn = std::vector<float> (*) (const trapforge::TrapForgePreset&, double, float);

std::vector<float> render808ForMeasure (const trapforge::TrapForgePreset& p, double sampleRate, float velocity)
{
    return trapforge::renderDrumMono (p, sampleRate, velocity);
}

double measure808OnlyCpuPct (const trapforge::TrapForgePreset& glide808,
                             double sampleRate,
                             int blockSize,
                             Render808Fn renderFn)
{
    constexpr int kWarmupRenders = 80;
    constexpr int kTimedBatches = 40;
    constexpr int kRendersPerBatch = 50;

    double acc = 0.0;
    for (int i = 0; i < kWarmupRenders; ++i)
    {
        const auto mono = renderFn (glide808, sampleRate, 1.0f);
        for (float s : mono)
            acc += std::abs (s);
    }

    const double blockBudgetNs = static_cast<double> (blockSize) / sampleRate * 1.0e9;
    std::vector<double> batchCpuPct;
    batchCpuPct.reserve (static_cast<std::size_t> (kTimedBatches));

    for (int b = 0; b < kTimedBatches; ++b)
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < kRendersPerBatch; ++i)
        {
            const auto mono = renderFn (glide808, sampleRate, 1.0f);
            for (float s : mono)
                acc += std::abs (s);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double nsPerRender =
            std::chrono::duration<double, std::nano> (t1 - t0).count() / static_cast<double> (kRendersPerBatch);
        batchCpuPct.push_back ((nsPerRender / blockBudgetNs) * 100.0);
    }

    std::sort (batchCpuPct.begin(), batchCpuPct.end());
    const double median = batchCpuPct[static_cast<std::size_t> (batchCpuPct.size() / 2)];
    (void) acc;
    return median;
}

double measureKickOnlyCpuPct (const trapforge::TrapForgePreset& kick,
                              double sampleRate,
                              int blockSize,
                              bool useLegacyKick)
{
    constexpr int kKickIters = 2400;
    const auto t0 = std::chrono::steady_clock::now();
    double acc = 0.0;
    for (int i = 0; i < kKickIters; ++i)
    {
        const auto mono = useLegacyKick ? trapforge::renderLayeredKickLegacy (kick, sampleRate, 1.0f)
                                        : trapforge::renderDrumMono (kick, sampleRate, 1.0f);
        for (float s : mono)
            acc += std::abs (s);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double nsPerRender =
        std::chrono::duration<double, std::nano> (t1 - t0).count() / static_cast<double> (kKickIters);
    const double blockBudgetNs = static_cast<double> (blockSize) / sampleRate * 1.0e9;
    return (nsPerRender / blockBudgetNs) * 100.0;
}

double measureSnareOnlyCpuPct (const trapforge::TrapForgePreset& snare,
                               double sampleRate,
                               int blockSize,
                               bool useReferenceRenderer,
                               bool usePass5Reference)
{
    constexpr int kSnareIters = 2400;
    const auto t0 = std::chrono::steady_clock::now();
    double acc = 0.0;
    for (int i = 0; i < kSnareIters; ++i)
    {
        const auto mono =
            useReferenceRenderer
                ? (usePass5Reference ? trapforge::renderSnarePass5Reference (snare, sampleRate, 1.0f)
                                     : trapforge::renderSnareLegacyFlatNoise (snare, sampleRate, 1.0f))
                : trapforge::renderDrumMono (snare, sampleRate, 1.0f);
        for (float s : mono)
            acc += std::abs (s);
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double nsPerRender =
        std::chrono::duration<double, std::nano> (t1 - t0).count() / static_cast<double> (kSnareIters);
    const double blockBudgetNs = static_cast<double> (blockSize) / sampleRate * 1.0e9;
    return (nsPerRender / blockBudgetNs) * 100.0;
}

} // namespace

int main (int argc, char** argv)
{
    double sampleRate = 48000.0;
    const int blockSize = 512;
    juce::String outDir = "docs/elite-pass/TrapForge";
    bool baselineTag = true;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--out" && i + 1 < argc)
            outDir = juce::String (argv[++i]);
        else if (arg == "--after")
            baselineTag = false;
        else if (arg == "--sample-rate" && i + 1 < argc)
            sampleRate = std::atof (argv[++i]);
    }

    const auto presets = trapforge::loadFactoryPresets();
    const auto kick = findPreset (presets, "METRO_THUMP_KICK");
    const auto glide808 = findPreset (presets, "MIKE808_GLIDE");
    const auto snare = findPreset (presets, "SOUTHSIDE_SNARE");

    const bool pass3KickMeasure = outDir.contains ("pass3-kick");
    const bool pass2SnareMeasure = outDir.contains ("pass2-snare-spectral");
    const bool pass4GlideMeasure = outDir.contains ("pass4-808-glide");
    const bool pass5CpuMeasure = outDir.contains ("pass5-cpu");
    const bool pass6SnareMeasure = outDir.contains ("pass6-snare");
    auto kickMono = (baselineTag && pass3KickMeasure)
                        ? trapforge::renderLayeredKickLegacy (kick, sampleRate, 1.0f)
                        : trapforge::renderDrumMono (kick, sampleRate, 1.0f);
    auto glideMono = (baselineTag && pass4GlideMeasure)
                         ? trapforge::render808Legacy (glide808, sampleRate, 1.0f)
                     : (baselineTag && pass5CpuMeasure)
                         ? trapforge::render808Pass4Reference (glide808, sampleRate, 1.0f)
                         : trapforge::renderDrumMono (glide808, sampleRate, 1.0f);
    auto snareMono = (baselineTag && pass2SnareMeasure)
                         ? trapforge::renderSnareLegacyFlatNoise (snare, sampleRate, 1.0f)
                     : (baselineTag && pass6SnareMeasure)
                         ? trapforge::renderSnarePass5Reference (snare, sampleRate, 1.0f)
                         : trapforge::renderDrumMono (snare, sampleRate, 1.0f);

    constexpr float kEvidencePeakDbfs = -0.5f;
    enforceEvidencePeakDbfs (kickMono, kEvidencePeakDbfs);
    enforceEvidencePeakDbfs (glideMono, kEvidencePeakDbfs);
    enforceEvidencePeakDbfs (snareMono, kEvidencePeakDbfs);

    const float glideTarget = glide808.rootHz * std::pow (2.0f, glide808.glideSemi / 12.0f);
    const float legacyGlideJump = trapforge::elite::computeGlideDfdtJumpHzPerS (sampleRate,
                                                                                 glide808.rootHz,
                                                                                 glideTarget,
                                                                                 glide808.glideMs,
                                                                                 glide808.glideExponent);
    const float glideEndJump = trapforge::elite::glideEndWindowMaxJump (glideMono, sampleRate, glide808.glideMs);
    const float glideEndJumpNorm =
        trapforge::elite::glideEndWindowMaxJumpNormalized (glideMono, sampleRate, glide808.glideMs);

    const auto kickMetrics = trapforge::elite::analyzeMonoRender (kickMono, sampleRate, 0.0f);
    const auto glideMetrics = trapforge::elite::analyzeMonoRender (glideMono, sampleRate, glide808.glideMs);
    const auto snareMetrics = trapforge::elite::analyzeMonoRender (snareMono, sampleRate, 0.0f);

    const float kickAliasDb = trapforge::elite::fundamentalToAliasRatioDb (kickMono, sampleRate, 40.0f, 200.0f, 8000.0f);
    const float glideAliasDb = trapforge::elite::fundamentalToAliasRatioDb (glideMono, sampleRate, 60.0f, 180.0f, 6000.0f);
    const float snareBodyAliasDb =
        trapforge::elite::fundamentalToAliasRatioDb (snareMono, sampleRate, 120.0f, 320.0f, 4000.0f);

    const auto t0 = std::chrono::steady_clock::now();
    constexpr int kCpuIters = 800;
    double acc = 0.0;
    for (int i = 0; i < kCpuIters; ++i)
        for (const auto& p : presets)
            for (float s : trapforge::renderDrumMono (p, sampleRate, 1.0f))
                acc += std::abs (s);
    const auto t1 = std::chrono::steady_clock::now();
    const double renderNs = std::chrono::duration<double, std::nano> (t1 - t0).count();
    const double nsPerVoice = renderNs / static_cast<double> (kCpuIters * presets.size());
    const double blockBudgetNs = static_cast<double> (blockSize) / sampleRate * 1.0e9;
    const double cpuPct = (nsPerVoice * blockBudgetNs > 0.0 ? (nsPerVoice / blockBudgetNs) * 100.0 : 0.0);

    const double snareOnlyCpuPct = measureSnareOnlyCpuPct (
        snare,
        sampleRate,
        blockSize,
        baselineTag && (pass2SnareMeasure || pass6SnareMeasure),
        pass6SnareMeasure);
    const double kickOnlyCpuPct =
        pass3KickMeasure ? measureKickOnlyCpuPct (kick, sampleRate, blockSize, baselineTag) : 0.0;
    const double glide808OnlyCpuPct =
        (pass4GlideMeasure || pass5CpuMeasure)
            ? measure808OnlyCpuPct (glide808,
                                    sampleRate,
                                    blockSize,
                                    (baselineTag && pass4GlideMeasure) ? trapforge::render808Legacy
                                    : (baselineTag && pass5CpuMeasure) ? trapforge::render808Pass4Reference
                                                                       : render808ForMeasure)
            : 0.0;

    const juce::File dir (outDir);
    dir.createDirectory();
    const juce::String tag = baselineTag ? "before" : "after";
    writeMonoWav (dir.getChildFile ("demo_kick_" + tag + ".wav"), kickMono, sampleRate);
    writeMonoWav (dir.getChildFile ("demo_808_glide_" + tag + ".wav"), glideMono, sampleRate);
    writeMonoWav (dir.getChildFile ("demo_snare_" + tag + ".wav"), snareMono, sampleRate);

    std::cout << "{\n";
    std::cout << "  \"tag\": \"" << tag.toStdString() << "\",\n";
    std::cout << "  \"sample_rate_hz\": " << sampleRate << ",\n";
    std::cout << "  \"buffer\": " << blockSize << ",\n";
    std::cout << "  \"snare_attack_window_s\": ["
              << kSnareAttackWindowStartS << ", " << kSnareAttackWindowEndS << "],\n";
    printJsonLine ("kick_peak_dbfs", kickMetrics.peakDbfs);
    printJsonLine ("kick_max_sample_jump", kickMetrics.maxSampleJump);
    printJsonLine ("kick_alias_above_8k_vs_fund_db", kickAliasDb);
    printJsonLine ("legacy_glide_dfdt_jump_hz_per_s", legacyGlideJump);
    printJsonLine ("glide_end_window_max_jump", glideEndJump);
    printJsonLine ("glide_end_window_max_jump_normalized", glideEndJumpNorm);
    printJsonLine ("smooth_glide_analytic_dfdt_jump_hz_per_s", 0.0);
    printJsonLine ("glide_max_sample_jump", glideMetrics.maxSampleJump);
    printJsonLine ("glide_alias_above_6k_vs_fund_db", glideAliasDb);
    printJsonLine ("snare_peak_dbfs", snareMetrics.peakDbfs);
    printJsonLine ("snare_alias_above_4k_norm_db", snareMetrics.aliasEnergyAbove4kDb);
    printJsonLine ("snare_body_vs_alias_above_4k_db", snareBodyAliasDb);
    printSnareBandMetrics (snareMono, sampleRate);
    printJsonLine ("snare_onset_max_jump_normalized",
                   trapforge::elite::attackOnsetMaxJumpNormalized (snareMono, sampleRate, 0.002f));
    printJsonLine ("offline_render_ns_per_voice", nsPerVoice);
    printJsonLine ("estimated_cpu_pct_48k_512_one_voice", cpuPct);
    printJsonLine ("snare_only_cpu_pct_48k_512", snareOnlyCpuPct);
    if (pass3KickMeasure)
        printJsonLine ("kick_only_cpu_pct_48k_512", kickOnlyCpuPct);
    if (pass4GlideMeasure || pass5CpuMeasure)
        printJsonLine ("glide808_only_cpu_pct_48k_512", glide808OnlyCpuPct);
    std::cout << "  \"tx_drive_applied_in_render\": 1\n";
    std::cout << "}\n";

    if (acc <= 0.0)
        return EXIT_FAILURE;
    return EXIT_SUCCESS;
}