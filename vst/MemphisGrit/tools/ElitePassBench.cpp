#include "../Source/PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr double kSampleRate = 48000.0;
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
      format.createWriterFor(stream.release(), kSampleRate, 1, 16, {}, 0));
  if (!writer) {
    std::fprintf(stderr, "Failed to create WAV writer for %s\n", path);
    return;
  }
  writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
  std::printf("Wrote %s (%zu samples, peak %.4f linear)\n", path, mono.size(), peak);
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
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(kSampleRate);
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
      const float t = static_cast<float>(sampleIndex + i) / static_cast<float>(kSampleRate);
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
  const double blockUs = 1.0e6 * static_cast<double>(kBlock) / kSampleRate;
  const double realtimePct = (us / blockUs) * 100.0;
  std::printf("CPU: %.2f us/block (%d samples @ %.0f Hz) = %.3f%% realtime\n", us, kBlock,
              kSampleRate, realtimePct);
  return us;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "Usage: %s <output_wav_path> [--cpu-only|--tone-1k <path>]\n", argv[0]);
    return 2;
  }
  const char* wavPath = argv[1];
  bool cpuOnly = false;
  const char* tone1kPath = nullptr;
  for (int i = 2; i < argc; ++i) {
    if (std::strcmp(argv[i], "--cpu-only") == 0) {
      cpuOnly = true;
    } else if (std::strcmp(argv[i], "--tone-1k") == 0 && i + 1 < argc) {
      tone1kPath = argv[++i];
    }
  }

  MemphisGritAudioProcessor proc;
  proc.prepareToPlay(kSampleRate, kBlock);
  setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
  setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
  setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.92f);
  setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.68f);
  setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.82f);
  setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -3.0f);

  std::printf("latency_samples=%d\n", proc.getLatencySamples());

  benchmarkCpu(proc, 8000);

  if (!cpuOnly) {
    const int total = static_cast<int>(kSampleRate * kRenderSeconds);
  const auto mono = renderPhonkStress(proc, total);
    writeWav(wavPath, mono);
    if (tone1kPath != nullptr) {
      const auto tone = render1kDrive(proc, total);
      writeWav(tone1kPath, tone);
    }
  }
  return 0;
}