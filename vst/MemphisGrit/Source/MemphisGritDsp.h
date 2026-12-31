#pragma once

/**
 * Memphis Grit — lo-fi distortion / vintage-sampler degradation (DiskLordz FX).
 *
 *   DRY ── latency-matched delay (= OS group delay) ─┐
 *                                                    ├── MIX → OUTPUT trim → ceiling
 *   WET  → SR-stable mid HP → 4× OS tanh drive → biquad lo-fi LP → TPDF bit crush → SR-extra post-LP (fs>48k)
 *        → sample-hold (hold crossfade duration scales with fs; drive / lo-fi / mid per host sample)
 */
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "biquad.h"
#include "parameter_smoothing.h"

class MemphisGritDsp {
public:
  static constexpr float kCeilingLinear = 0.944060876285209f; // -0.5 dBFS

  void prepare(double sampleRate, int maxBlockSize, int numChannels);
  void reset();

  int getLatencySamples() const noexcept;

  void setDrive(float norm01) noexcept { driveTarget_ = norm01; }
  void setLofi(float norm01) noexcept { lofiTarget_ = norm01; }
  void setMid(float norm01) noexcept { midTarget_ = norm01; }
  void setMix(float norm01) noexcept { mixTarget_ = norm01; }
  void setOutputGainDb(float db) noexcept { outputGainDbTarget_ = db; }

  void process(juce::AudioBuffer<float>& buffer);

  /** Contract surface for headless tests (not realtime UI). */
  float midHpAlpha() const noexcept { return hpSmoothAlpha_; }
  int holdIntervalSamples(float lofiNorm) const noexcept { return holdInterval(lofiNorm); }
  int holdCrossfadeSamplesTest() const noexcept { return holdCrossfadeSamples(); }

private:
  static float softClip(float x, float drive) noexcept;
  float quantizeBits(float x, float lofiNorm, int channel) noexcept;
  static float decimLpHz(float lofiNorm) noexcept;
  int holdInterval(float lofiNorm) const noexcept;
  int holdCrossfadeSamples() const noexcept;
  static float applyMidGrit(float x, float midNorm) noexcept;

  void runPostDecimationSample(float& sample, float lofi, int channel) noexcept;
  void updateDecimLpCoeffs(int channel, float freqHz) noexcept;
  void updatePostQuantLpState(int channel, float lofiNorm) noexcept;
  float applyPostQuantLp(float x, float lofiNorm, int channel) noexcept;
  void delayDryToMatchWetLatency() noexcept;

  juce::AudioBuffer<float> dryBuffer_;
  juce::AudioBuffer<float> wetBuffer_;

  std::unique_ptr<juce::dsp::Oversampling<float>> oversampling_;
  juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dryLatencyDelay_;
  int dryLatencySamples_ = 0;

  DspParamSmooth driveSmooth_;
  DspParamSmooth lofiSmooth_;
  DspParamSmooth midSmooth_;
  DspParamSmooth mixSmooth_;
  DspParamSmooth gainSmooth_;

  float driveTarget_ = 0.35f;
  float lofiTarget_ = 0.4f;
  float midTarget_ = 0.5f;
  float mixTarget_ = 1.0f;
  float outputGainDbTarget_ = 0.0f;

  double sampleRate_ = 48000.0;
  int maxBlockSize_ = 512;
  int numChannels_ = 2;

  std::vector<int> holdCounters_;
  std::vector<int> holdIntervals_;
  std::vector<float> holdValues_;
  std::vector<float> hpState_;
  std::vector<DspBiquad> decimBiquad1_;
  std::vector<DspBiquad> decimBiquad2_;
  std::vector<float> decimFcCached_;
  std::vector<uint32_t> ditherState_;
  std::vector<float> postQuantLpState_;
  std::vector<float> postQuantLpAlpha_;
  float hpSmoothAlpha_ = 0.985f;
  static constexpr float kMidHpHz = 95.0f;
  std::vector<int> holdXfadeLeft_;
  std::vector<float> holdXfadeFrom_;
  static constexpr int kHoldCrossfadeSamples = 4;
  static constexpr size_t kOsFactor = 4;

  std::vector<float> wetDriveStep_;
  std::vector<float> wetLofiStep_;
  std::vector<float> wetMidStep_;
};