#include "../Source/PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

double gSampleRate = 48000.0;
constexpr int kBlock = 512;
constexpr int kRenderSeconds = 4;

void setParam(MemphisGritAudioProcessor& p, const char* id, float value) {
  if (auto* param = p.getAPVTS().getParameter(id)) {
    param->setValueNotifyingHost(param->convertTo0to1(value));
  }
}

void setBool(MemphisGritAudioProcessor& p, const char* id, bool on) {
  if (auto* param = p.getAPVTS().getParameter(id)) {
    param->setValueNotifyingHost(on ? 1.0f : 0.0f);
  }
}

float applyCeiling(float x) {
  return juce::jlimit(-MemphisGritDsp::kCeilingLinear, MemphisGritDsp::kCeilingLinear, x);
}

void writeWav(const char* path, const std::vector<float>& mono) {
  juce::AudioBuffer<float> buf(1, static_cast<int>(mono.size()));
  float peak = 0.0f;
  for (int i = 0; i < buf.getNumSamples(); ++i) {
    const float s = applyCeiling(mono[static_cast<size_t>(i)]);
    buf.setSample(0, i, s);
    peak = juce::jmax(peak, std::abs(s));
  }
  if (peak > 1.0e-6f && peak > MemphisGritDsp::kCeilingLinear) {
    buf.applyGain(MemphisGritDsp::kCeilingLinear / peak);
  }

  juce::File outFile(path);
  outFile.getParentDirectory().createDirectory();
  std::unique_ptr<juce::FileOutputStream> stream(outFile.createOutputStream());
  if (!stream) {
    std::fprintf(stderr, "Failed to open %s\n", path);
    return;
  }

  juce::WavAudioFormat format;
  std::unique_ptr<juce::AudioFormatWriter> writer(
      format.createWriterFor(stream.release(), gSampleRate, 1, 16, {}, 0));
  if (!writer) {
    std::fprintf(stderr, "Failed to create WAV writer for %s\n", path);
    return;
  }
  writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
  std::printf("Wrote %s (%zu samples, peak %.4f linear)\n", path, mono.size(), peak);
}

static void applyLofiOnlyParams(MemphisGritAudioProcessor& proc) {
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.18f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.88f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.55f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -6.0f);
}

std::vector<float> renderLofiTone(MemphisGritAudioProcessor& proc, int totalSamples) {
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> block(2, kBlock);
  constexpr float kHz = 540.0f;

  applyLofiOnlyParams(proc);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kBlock, totalSamples - written);
    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.58f * std::sin(juce::MathConstants<float>::twoPi * kHz * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }
    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

static void applyDriveOnlyParams(MemphisGritAudioProcessor& proc) {
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.65f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -6.0f);
}

std::vector<float> render1kDrive(MemphisGritAudioProcessor& proc, int totalSamples) {
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> block(2, kBlock);
  constexpr float kHz = 3500.0f;

  applyDriveOnlyParams(proc);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kBlock, totalSamples - written);
    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.55f * std::sin(juce::MathConstants<float>::twoPi * kHz * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }
    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

std::vector<float> renderPhonkStress(MemphisGritAudioProcessor& proc, int totalSamples) {
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> block(2, kBlock);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kBlock, totalSamples - written);
    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      // Memphis/phonk stress: detuned cowbell-ish partials + 808-ish sine.
      const float x = 0.42f * std::sin(juce::MathConstants<float>::twoPi * 540.0f * t) +
                      0.28f * std::sin(juce::MathConstants<float>::twoPi * 800.0f * t) +
                      0.55f * std::sin(juce::MathConstants<float>::twoPi * 55.0f * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kBlock; ++i) {
      block.setSample(0, i, 0.0f);
      block.setSample(1, i, 0.0f);
    }

    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

/** Fast lo-fi ramp on 220 Hz Memphis bass (full wet) — hold/decimation automation zipper. */
std::vector<float> renderLofiSweep(MemphisGritAudioProcessor& proc, int totalSamples) {
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  constexpr int kSweepBlock = 64;
  juce::AudioBuffer<float> block(2, kSweepBlock);

  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.55f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.62f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -5.0f);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kSweepBlock, totalSamples - written);
    const float t0 = static_cast<float>(sampleIndex) / static_cast<float>(gSampleRate);
    const float lofi =
        juce::jlimit(0.0f, 1.0f, juce::jmap(t0, 0.25f, 1.75f, 0.05f, 0.95f));
    setParam(proc, MemphisGritAudioProcessor::kParamLofi, lofi);

    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.62f * std::sin(juce::MathConstants<float>::twoPi * 220.0f * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kSweepBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }

    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

/** Fast drive ramp on 220 Hz Memphis bass (full wet) — exposes wet-path drive zipper. */
std::vector<float> renderDriveSweep(MemphisGritAudioProcessor& proc, int totalSamples) {
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  constexpr int kSweepBlock = 64;
  juce::AudioBuffer<float> block(2, kSweepBlock);

  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.58f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.74f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -5.0f);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kSweepBlock, totalSamples - written);
    const float t0 = static_cast<float>(sampleIndex) / static_cast<float>(gSampleRate);
    const float drive =
        juce::jlimit(0.0f, 1.0f, juce::jmap(t0, 0.25f, 1.75f, 0.12f, 0.98f));
    setParam(proc, MemphisGritAudioProcessor::kParamDrive, drive);

    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.62f * std::sin(juce::MathConstants<float>::twoPi * 220.0f * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kSweepBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }

    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

/** Steady 220 Hz + heavy mid grit — sample-rate stability probe for mid emphasis HPF. */
std::vector<float> renderMidEmphasisStress(MemphisGritAudioProcessor& proc, int totalSamples) {
  constexpr float kHz = 220.0f;
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> block(2, kBlock);

  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.42f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.15f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.88f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -5.0f);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kBlock, totalSamples - written);
    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.62f * std::sin(juce::MathConstants<float>::twoPi * kHz * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }
    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

/** Steady ~1.5 kHz @ mix 0.5 (mild grit) — wet/dry latency / phase coherence probe. */
std::vector<float> renderMixHalfCoherence(MemphisGritAudioProcessor& proc, int totalSamples) {
  constexpr float kHz = 1547.0f;
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> block(2, kBlock);

  proc.prepareToPlay(gSampleRate, kBlock);
  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 0.5f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.08f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.04f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -5.0f);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kBlock, totalSamples - written);
    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.55f * std::sin(juce::MathConstants<float>::twoPi * kHz * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }
    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

/** Fast mix + lo-fi ramp while holding 220 Hz Memphis bass tone — exposes block-rate zipper. */
std::vector<float> renderParamSweep(MemphisGritAudioProcessor& proc, int totalSamples) {
  std::vector<float> out(static_cast<size_t>(totalSamples), 0.0f);
  juce::MidiBuffer midi;
  constexpr int kSweepBlock = 64;
  juce::AudioBuffer<float> block(2, kSweepBlock);

  proc.prepareToPlay(gSampleRate, kSweepBlock);
  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.72f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.62f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.78f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -4.0f);

  int written = 0;
  int sampleIndex = 0;
  while (written < totalSamples) {
    const int n = juce::jmin(kSweepBlock, totalSamples - written);
    const float t0 = static_cast<float>(sampleIndex) / static_cast<float>(gSampleRate);
    const float mix =
        juce::jlimit(0.0f, 1.0f, juce::jmap(t0, 0.25f, 1.75f, 0.0f, 1.0f));
    setParam(proc, MemphisGritAudioProcessor::kParamMix, mix);

    for (int i = 0; i < n; ++i) {
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(gSampleRate);
      const float x = 0.62f * std::sin(juce::MathConstants<float>::twoPi * 220.0f * t);
      block.setSample(0, i, x);
      block.setSample(1, i, x);
    }
    for (int i = n; i < kSweepBlock; ++i) {
      block.clear(0, i, 1);
      block.clear(1, i, 1);
    }

    proc.processBlock(block, midi);
    for (int i = 0; i < n; ++i) {
      out[static_cast<size_t>(written + i)] = block.getSample(0, i);
    }
    written += n;
    sampleIndex += n;
  }
  return out;
}

double benchmarkCpu(MemphisGritAudioProcessor& proc, int iterations) {
  juce::MidiBuffer midi;
  juce::AudioBuffer<float> block(2, kBlock);
  for (int i = 0; i < kBlock; ++i) {
    const float x = 0.35f * std::sin(0.11f * static_cast<float>(i));
    block.setSample(0, i, x);
    block.setSample(1, i, x);
  }

  for (int w = 0; w < 50; ++w) {
    proc.processBlock(block, midi);
  }

  const auto t0 = std::chrono::steady_clock::now();
  for (int n = 0; n < iterations; ++n) {
    proc.processBlock(block, midi);
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double us =
      std::chrono::duration<double, std::micro>(t1 - t0).count() / static_cast<double>(iterations);
  const double blockUs = 1.0e6 * static_cast<double>(kBlock) / gSampleRate;
  const double realtimePct = (us / blockUs) * 100.0;
  std::printf("CPU: %.2f us/block (%d samples @ %.0f Hz) = %.3f%% realtime\n", us, kBlock,
              gSampleRate, realtimePct);
  return us;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(
        stderr,
        "Usage: %s <out> [--cpu-only|--tone-1k <p>|--param-sweep <p>|--mix-half <p>|--drive-sweep <p>|--lofi-sweep <p>|--lofi-tone <p>]\n",
        argv[0]);
    return 2;
  }
  const char* wavPath = argv[1];
  bool cpuOnly = false;
  const char* tone1kPath = nullptr;
  const char* paramSweepPath = nullptr;
  const char* mixHalfPath = nullptr;
  const char* driveSweepPath = nullptr;
  const char* lofiSweepPath = nullptr;
  const char* lofiTonePath = nullptr;
  const char* midStressPath = nullptr;
  for (int i = 2; i < argc; ++i) {
    if (std::strcmp(argv[i], "--sample-rate") == 0 && i + 1 < argc) {
      gSampleRate = std::atof(argv[++i]);
    } else if (std::strcmp(argv[i], "--cpu-only") == 0) {
      cpuOnly = true;
    } else if (std::strcmp(argv[i], "--tone-1k") == 0 && i + 1 < argc) {
      tone1kPath = argv[++i];
    } else if (std::strcmp(argv[i], "--param-sweep") == 0 && i + 1 < argc) {
      paramSweepPath = argv[++i];
    } else if (std::strcmp(argv[i], "--mix-half") == 0 && i + 1 < argc) {
      mixHalfPath = argv[++i];
    } else if (std::strcmp(argv[i], "--drive-sweep") == 0 && i + 1 < argc) {
      driveSweepPath = argv[++i];
    } else if (std::strcmp(argv[i], "--lofi-sweep") == 0 && i + 1 < argc) {
      lofiSweepPath = argv[++i];
    } else if (std::strcmp(argv[i], "--lofi-tone") == 0 && i + 1 < argc) {
      lofiTonePath = argv[++i];
    } else if (std::strcmp(argv[i], "--mid-stress") == 0 && i + 1 < argc) {
      midStressPath = argv[++i];
    }
  }

  MemphisGritAudioProcessor proc;
  proc.prepareToPlay(gSampleRate, kBlock);
  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.92f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.68f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.82f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -3.0f);

  std::printf("latency_samples=%d\n", proc.getLatencySamples());

  benchmarkCpu(proc, 8000);

  if (!cpuOnly) {
    const int total = static_cast<int>(gSampleRate * kRenderSeconds);
  const auto mono = renderPhonkStress(proc, total);
    writeWav(wavPath, mono);
    if (tone1kPath != nullptr) {
      const auto tone = render1kDrive(proc, total);
      writeWav(tone1kPath, tone);
    }
    if (paramSweepPath != nullptr) {
      const auto sweep = renderParamSweep(proc, total);
      writeWav(paramSweepPath, sweep);
    }
    if (mixHalfPath != nullptr) {
      const auto half = renderMixHalfCoherence(proc, total);
      writeWav(mixHalfPath, half);
    }
    if (driveSweepPath != nullptr) {
      const auto sweep = renderDriveSweep(proc, total);
      writeWav(driveSweepPath, sweep);
    }
    if (lofiSweepPath != nullptr) {
      const auto sweep = renderLofiSweep(proc, total);
      writeWav(lofiSweepPath, sweep);
    }
    if (lofiTonePath != nullptr) {
      const auto lofi = renderLofiTone(proc, total);
      writeWav(lofiTonePath, lofi);
    }
    if (midStressPath != nullptr) {
      const auto mid = renderMidEmphasisStress(proc, total);
      writeWav(midStressPath, mid);
    }
  }
  return 0;
}