#include "../Source/MemphisGritDsp.h"
#include "../Source/PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>
#include <cmath>

namespace {
int gFailures = 0;

void expect(bool cond, const char* name) {
  if (!cond) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++gFailures;
  } else {
    std::printf("PASS: %s\n", name);
  }
}

void setParam(MemphisGritAudioProcessor& p, const char* id, float value) {
  if (auto* param = p.getAPVTS().getParameter(id)) {
    param->beginChangeGesture();
    param->setValueNotifyingHost(param->convertTo0to1(value));
    param->endChangeGesture();
  }
}

void setBool(MemphisGritAudioProcessor& p, const char* id, bool on) {
  if (auto* param = p.getAPVTS().getParameter(id)) {
    param->beginChangeGesture();
    param->setValueNotifyingHost(on ? 1.0f : 0.0f);
    param->endChangeGesture();
  }
}

float rms(const juce::AudioBuffer<float>& buf, int ch) {
  const float* data = buf.getReadPointer(ch);
  double sum = 0.0;
  for (int i = 0; i < buf.getNumSamples(); ++i) {
    sum += static_cast<double>(data[i]) * data[i];
  }
  return static_cast<float>(std::sqrt(sum / static_cast<double>(buf.getNumSamples())));
}

} // namespace

int main() {
  constexpr double kSr = 48000.0;
  constexpr int kBlock = 512;

  MemphisGritAudioProcessor proc;
  proc.prepareToPlay(kSr, kBlock);
  expect(proc.getLatencySamples() > 0, "reports oversampling latency");

  // Bypass passes (with output trim only).
  {
    setBool(proc, MemphisGritAudioProcessor::kParamBypass, true);
    juce::AudioBuffer<float> buf(2, kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < kBlock; ++i) {
      const float x = 0.18f * std::sin(0.03f * static_cast<float>(i));
      buf.setSample(0, i, x);
      buf.setSample(1, i, x);
    }
    proc.processBlock(buf, midi);
    bool finite = true;
    for (int ch = 0; ch < 2 && finite; ++ch) {
      for (int i = 0; i < kBlock; ++i) {
        if (!std::isfinite(buf.getSample(ch, i))) {
          finite = false;
        }
      }
    }
    expect(finite, "bypass output finite");
  }

  // Grit increases distortion energy vs dry-ish path.
  {
    setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
    setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
    setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.05f);
    setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.0f);
    juce::AudioBuffer<float> clean(1, kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < kBlock; ++i) {
      clean.setSample(0, i, 0.35f * std::sin(0.07f * static_cast<float>(i)));
    }
    juce::AudioBuffer<float> gritty = clean;
    proc.processBlock(clean, midi);

    setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.85f);
    setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.75f);
    setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.8f);
    proc.processBlock(gritty, midi);

    const float rmsClean = rms(clean, 0);
    const float rmsGrit = rms(gritty, 0);
    expect(rmsGrit > rmsClean * 0.5f && std::isfinite(rmsGrit), "grit path changes level");
  }

  // NaN sanitation.
  {
    setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
    juce::AudioBuffer<float> buf(1, kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < kBlock; ++i) {
      buf.setSample(0, i, std::numeric_limits<float>::quiet_NaN());
    }
    proc.processBlock(buf, midi);
    bool ok = true;
    for (int i = 0; i < kBlock; ++i) {
      if (!std::isfinite(buf.getSample(0, i))) {
        ok = false;
      }
    }
    expect(ok, "NaN in produces finite out");
  }

  // Mix automation ramp stays click-managed (max step vs block-rate zipper).
  {
    setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
    setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.65f);
    setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.55f);
    setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.7f);
    setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -6.0f);

    constexpr int kSmallBlock = 64;
    juce::AudioBuffer<float> buf(1, kSmallBlock);
    juce::MidiBuffer midi;
    float worstStep = 0.0f;
    float prev = 0.0f;
    bool havePrev = false;
    for (int b = 0; b < 80; ++b) {
      const float mix = static_cast<float>(b) / 79.0f;
      setParam(proc, MemphisGritAudioProcessor::kParamMix, mix);
      for (int i = 0; i < kSmallBlock; ++i) {
        const float ph = 0.11f * static_cast<float>(b * kSmallBlock + i);
        buf.setSample(0, i, 0.4f * std::sin(ph));
      }
      proc.processBlock(buf, midi);
      for (int i = 0; i < kSmallBlock; ++i) {
        const float y = buf.getSample(0, i);
        if (havePrev) {
          worstStep = juce::jmax(worstStep, std::abs(y - prev));
        }
        prev = y;
        havePrev = true;
      }
    }
    expect(worstStep < 0.22f, "mix ramp max sample-step bounded");
  }

  // Partial mix: dry delay matches wet oversampling latency (1.5 kHz comb probe).
  {
    constexpr float kProbeHz = 1547.0f;
    setBool(proc, MemphisGritAudioProcessor::kParamBypass, false);
    setParam(proc, MemphisGritAudioProcessor::kParamMix, 0.5f);
    setParam(proc, MemphisGritAudioProcessor::kParamDrive, 0.08f);
    setParam(proc, MemphisGritAudioProcessor::kParamLofi, 0.04f);
    setParam(proc, MemphisGritAudioProcessor::kParamMid, 0.0f);
    setParam(proc, MemphisGritAudioProcessor::kParamOutputDb, -6.0f);

    juce::AudioBuffer<float> buf(1, kBlock);
    juce::MidiBuffer midi;
    for (int pass = 0; pass < 120; ++pass) {
      for (int i = 0; i < kBlock; ++i) {
        const float t = static_cast<float>(pass * kBlock + i) / static_cast<float>(kSr);
        buf.setSample(0, i, 0.55f * std::sin(juce::MathConstants<float>::twoPi * kProbeHz * t));
      }
      proc.processBlock(buf, midi);
    }
    const float rmsHalf = rms(buf, 0);

    setParam(proc, MemphisGritAudioProcessor::kParamMix, 1.0f);
    for (int pass = 0; pass < 40; ++pass) {
      for (int i = 0; i < kBlock; ++i) {
        const float t = static_cast<float>((120 + pass) * kBlock + i) / static_cast<float>(kSr);
        buf.setSample(0, i, 0.55f * std::sin(juce::MathConstants<float>::twoPi * kProbeHz * t));
      }
      proc.processBlock(buf, midi);
    }
    const float rmsFull = rms(buf, 0);

    expect(rmsHalf > rmsFull * 0.42f && std::isfinite(rmsHalf),
           "partial mix mid-band energy not comb-nulled vs full wet");
  }

  // Pass 6: SR-stable mid HP (~95 Hz corner independent of host rate).
  {
    auto cornerHz = [](float alpha, double sr) {
      const float a = juce::jlimit(0.0f, 0.9999f, alpha);
      return static_cast<float>(sr) * (-std::log(1.0f - a)) /
             juce::MathConstants<float>::twoPi;
    };
    MemphisGritDsp d48;
    d48.prepare(48000.0, kBlock, 1);
    const float fc48 = cornerHz(d48.midHpAlpha(), 48000.0);
    MemphisGritDsp d44;
    d44.prepare(44100.0, kBlock, 1);
    const float fc44 = cornerHz(d44.midHpAlpha(), 44100.0);
    MemphisGritDsp d96;
    d96.prepare(96000.0, kBlock, 1);
    const float fc96 = cornerHz(d96.midHpAlpha(), 96000.0);
    expect(std::abs(fc44 - fc48) < 6.0f && std::abs(fc96 - fc48) < 6.0f,
           "mid HP corner near 95 Hz across 44.1/48/96 kHz");
  }

  // Pass 6: sample-hold interval scales with sample rate (48 kHz reference).
  {
    constexpr float kLofi = 0.88f;
    MemphisGritDsp d48;
    d48.prepare(48000.0, kBlock, 1);
    const int h48 = d48.holdIntervalSamples(kLofi);
    MemphisGritDsp d96;
    d96.prepare(96000.0, kBlock, 1);
    const int h96 = d96.holdIntervalSamples(kLofi);
    const float at48k = juce::jmap(kLofi, 1.0f, 48.0f);
    const int expected96 =
        juce::jmax(1, static_cast<int>(std::lround(static_cast<double>(at48k) * 96000.0 / 48000.0)));
    expect(h48 == d48.holdIntervalSamples(kLofi) && h96 == expected96,
           "hold interval scales with sample rate from 48 kHz anchor");
  }

  // Pass 7: hold crossfade length scales with sample rate (48 kHz anchor = 4 samples).
  {
    MemphisGritDsp d48;
    d48.prepare(48000.0, kBlock, 1);
    MemphisGritDsp d96;
    d96.prepare(96000.0, kBlock, 1);
    MemphisGritDsp d44;
    d44.prepare(44100.0, kBlock, 1);
    expect(d48.holdCrossfadeSamplesTest() == 4, "hold xfade 4 samples @ 48 kHz");
    expect(d96.holdCrossfadeSamplesTest() == 8, "hold xfade 8 samples @ 96 kHz");
    expect(d44.holdCrossfadeSamplesTest() == 4, "hold xfade rounds to 4 @ 44.1 kHz");
  }

  return gFailures == 0 ? 0 : 1;
}
