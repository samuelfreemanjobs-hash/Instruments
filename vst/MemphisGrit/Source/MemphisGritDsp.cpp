#include "MemphisGritDsp.h"

#include <cmath>

namespace {
constexpr float kSmoothMs = 12.0f;
constexpr float kGainSmoothMs = 15.0f;
constexpr float kDecimBwQ1 = 0.54119610f;
constexpr float kDecimBwQ2 = 1.30656301f;
constexpr float kDecimFcUpdateThresholdHz = 35.0f;
constexpr float kLofiBypassThreshold = 1.0e-5f;
constexpr float kLofiFilterFadeNorm = 0.004f;

float tpdfDither(uint32_t& state) noexcept {
  state = state * 1664525u + 1013904223u;
  const float r1 = static_cast<float>(state & 0xFFFFu) * (1.0f / 65536.0f) - 0.5f;
  state = state * 1664525u + 1013904223u;
  const float r2 = static_cast<float>(state & 0xFFFFu) * (1.0f / 65536.0f) - 0.5f;
  return r1 + r2;
}
} // namespace

void MemphisGritDsp::prepare(double sampleRate, int maxBlockSize, int numChannels) {
  sampleRate_ = sampleRate;
  maxBlockSize_ = maxBlockSize;
  numChannels_ = juce::jmax(1, numChannels);

  dryBuffer_.setSize(numChannels_, maxBlockSize_);
  wetBuffer_.setSize(numChannels_, maxBlockSize_);

  oversampling_ = std::make_unique<juce::dsp::Oversampling<float>>(
      static_cast<size_t>(numChannels_), 2,
      juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
  oversampling_->initProcessing(static_cast<size_t>(maxBlockSize_));
  oversampling_->reset();

  dryLatencySamples_ = getLatencySamples();
  juce::dsp::ProcessSpec dryDelaySpec;
  dryDelaySpec.sampleRate = sampleRate;
  dryDelaySpec.maximumBlockSize = static_cast<juce::uint32>(maxBlockSize_);
  dryDelaySpec.numChannels = static_cast<juce::uint32>(numChannels_);
  dryLatencyDelay_.setMaximumDelayInSamples(dryLatencySamples_ + maxBlockSize + 8);
  dryLatencyDelay_.prepare(dryDelaySpec);
  dryLatencyDelay_.setDelay(static_cast<float>(dryLatencySamples_));

  holdCounters_.assign(static_cast<size_t>(numChannels_), 0);
  holdIntervals_.assign(static_cast<size_t>(numChannels_), 1);
  holdValues_.assign(static_cast<size_t>(numChannels_), 0.0f);
  hpState_.assign(static_cast<size_t>(numChannels_), 0.0f);
  decimBiquad1_.assign(static_cast<size_t>(numChannels_), DspBiquad{});
  decimBiquad2_.assign(static_cast<size_t>(numChannels_), DspBiquad{});
  decimFcCached_.assign(static_cast<size_t>(numChannels_), -1.0f);
  ditherState_.assign(static_cast<size_t>(numChannels_), 0u);
  postQuantLpState_.assign(static_cast<size_t>(numChannels_), 0.0f);
  postQuantLpAlpha_.assign(static_cast<size_t>(numChannels_), 0.0f);
  const float sr = static_cast<float>(sampleRate_);
  hpSmoothAlpha_ =
      1.0f - std::exp(-juce::MathConstants<float>::twoPi * kMidHpHz / juce::jmax(sr, 1.0f));
  for (size_t ch = 0; ch < static_cast<size_t>(numChannels_); ++ch) {
    updateDecimLpCoeffs(static_cast<int>(ch), 18000.0f);
    decimBiquad1_[ch].reset();
    decimBiquad2_[ch].reset();
    ditherState_[ch] = static_cast<uint32_t>(0xA511C7Du + static_cast<uint32_t>(ch) * 7919u);
  }
  holdXfadeLeft_.assign(static_cast<size_t>(numChannels_), 0);
  holdXfadeFrom_.assign(static_cast<size_t>(numChannels_), 0.0f);
  wetDriveStep_.assign(static_cast<size_t>(juce::jmax(1, maxBlockSize)), 0.0f);
  wetLofiStep_.assign(static_cast<size_t>(juce::jmax(1, maxBlockSize)), 0.0f);
  wetMidStep_.assign(static_cast<size_t>(juce::jmax(1, maxBlockSize)), 0.0f);

  driveSmooth_.setTargetCoeff(kSmoothMs, sr);
  lofiSmooth_.setTargetCoeff(kSmoothMs, sr);
  midSmooth_.setTargetCoeff(kSmoothMs, sr);
  mixSmooth_.setTargetCoeff(kSmoothMs, sr);
  gainSmooth_.setTargetCoeff(kGainSmoothMs, sr);

  driveSmooth_.reset(driveTarget_);
  lofiSmooth_.reset(lofiTarget_);
  midSmooth_.reset(midTarget_);
  mixSmooth_.reset(mixTarget_);
  gainSmooth_.reset(outputGainDbTarget_);

  reset();
}

void MemphisGritDsp::reset() {
  if (oversampling_) {
    oversampling_->reset();
  }
  std::fill(holdCounters_.begin(), holdCounters_.end(), 0);
  std::fill(holdIntervals_.begin(), holdIntervals_.end(), 1);
  std::fill(holdValues_.begin(), holdValues_.end(), 0.0f);
  std::fill(hpState_.begin(), hpState_.end(), 0.0f);
  for (auto& bq : decimBiquad1_) {
    bq.reset();
  }
  for (auto& bq : decimBiquad2_) {
    bq.reset();
  }
  std::fill(decimFcCached_.begin(), decimFcCached_.end(), -1.0f);
  std::fill(holdXfadeLeft_.begin(), holdXfadeLeft_.end(), 0);
  std::fill(holdXfadeFrom_.begin(), holdXfadeFrom_.end(), 0.0f);
  std::fill(postQuantLpState_.begin(), postQuantLpState_.end(), 0.0f);
  std::fill(postQuantLpAlpha_.begin(), postQuantLpAlpha_.end(), 0.0f);
  dryLatencyDelay_.reset();
}

int MemphisGritDsp::getLatencySamples() const noexcept {
  return oversampling_ ? static_cast<int>(oversampling_->getLatencyInSamples()) : 0;
}

float MemphisGritDsp::softClip(float x, float drive) noexcept {
  const float g = 1.0f + drive * 11.0f;
  const float y = std::tanh(x * g);
  const float norm = std::tanh(g);
  return norm > 1.0e-6f ? y / norm : x;
}

float MemphisGritDsp::decimLpHz(float lofiNorm) noexcept {
  if (lofiNorm <= kLofiBypassThreshold) {
    return 0.0f;
  }
  return juce::jmap(lofiNorm, 18000.0f, 2800.0f);
}

void MemphisGritDsp::updateDecimLpCoeffs(int channel, float freqHz) noexcept {
  const size_t ch = static_cast<size_t>(juce::jmax(0, channel));
  if (ch >= decimFcCached_.size()) {
    return;
  }
  if (decimFcCached_[ch] >= 0.0f &&
      std::abs(freqHz - decimFcCached_[ch]) < kDecimFcUpdateThresholdHz) {
    return;
  }
  decimFcCached_[ch] = freqHz;
  const float sr = static_cast<float>(sampleRate_);
  decimBiquad1_[ch].setLowpass(sr, freqHz, kDecimBwQ1);
  decimBiquad2_[ch].setLowpass(sr, freqHz, kDecimBwQ2);
}

float MemphisGritDsp::quantizeBits(float x, float lofiNorm, int channel) noexcept {
  if (lofiNorm <= 1.0e-5f) {
    return x;
  }
  const float bits = juce::jmap(lofiNorm, 16.0f, 5.0f);
  const float steps = std::pow(2.0f, bits - 1.0f);
  const float step = 1.0f / juce::jmax(steps, 1.0f);
  const size_t ch = static_cast<size_t>(juce::jmax(0, channel));
  const float dither = tpdfDither(ditherState_[ch]) * step * 0.25f;
  const float q = std::round((x + dither) * steps) / steps;
  return std::isfinite(q) ? q : 0.0f;
}

int MemphisGritDsp::holdInterval(float lofiNorm) const noexcept {
  if (lofiNorm <= 1.0e-5f) {
    return 1;
  }
  const float at48k = juce::jmap(lofiNorm, 1.0f, 48.0f);
  const float scaled =
      at48k * static_cast<float>(sampleRate_ > 0.0 ? sampleRate_ : 48000.0) / 48000.0f;
  return juce::jmax(1, static_cast<int>(std::lround(scaled)));
}

int MemphisGritDsp::holdCrossfadeSamples() const noexcept {
  const double sr = sampleRate_ > 0.0 ? sampleRate_ : 48000.0;
  const int n = static_cast<int>(
      std::lround(static_cast<double>(kHoldCrossfadeSamples) * sr / 48000.0));
  return juce::jmax(1, n);
}

void MemphisGritDsp::updatePostQuantLpState(int channel, float lofiNorm) noexcept {
  const size_t ch = static_cast<size_t>(juce::jmax(0, channel));
  if (ch >= postQuantLpAlpha_.size()) {
    return;
  }
  if (lofiNorm <= kLofiBypassThreshold || sampleRate_ <= 48000.0) {
    postQuantLpAlpha_[ch] = 0.0f;
    return;
  }
  const float fc =
      decimLpHz(lofiNorm) * static_cast<float>(48000.0 / sampleRate_);
  const float sr = static_cast<float>(sampleRate_);
  postQuantLpAlpha_[ch] =
      1.0f - std::exp(-juce::MathConstants<float>::twoPi * fc / juce::jmax(sr, 1.0f));
}

float MemphisGritDsp::applyPostQuantLp(float x, float lofiNorm, int channel) noexcept {
  const size_t ch = static_cast<size_t>(juce::jmax(0, channel));
  if (ch >= postQuantLpState_.size()) {
    return x;
  }
  updatePostQuantLpState(channel, lofiNorm);
  const float a = postQuantLpAlpha_[ch];
  if (a <= 1.0e-6f) {
    return x;
  }
  float& y = postQuantLpState_[ch];
  y += a * (x - y);
  return y;
}

float MemphisGritDsp::applyMidGrit(float x, float midNorm) noexcept {
  if (midNorm <= 1.0e-5f) {
    return x;
  }
  const float pos = juce::jmax(0.0f, x);
  const float neg = juce::jmin(0.0f, x);
  return pos * (1.0f + midNorm * 0.9f) + neg * (1.0f + midNorm * 0.35f);
}

void MemphisGritDsp::runPostDecimationSample(float& sample, float lofi, int channel) noexcept {
  int& holdCounter = holdCounters_[static_cast<size_t>(channel)];
  int& holdEvery = holdIntervals_[static_cast<size_t>(channel)];
  float& holdVal = holdValues_[static_cast<size_t>(channel)];
  int& xfadeLeft = holdXfadeLeft_[static_cast<size_t>(channel)];
  float& xfadeFrom = holdXfadeFrom_[static_cast<size_t>(channel)];

  const size_t ch = static_cast<size_t>(channel);
  float x = sample;
  if (lofi > kLofiBypassThreshold) {
    const float fc = decimLpHz(lofi);
    updateDecimLpCoeffs(channel, fc);
    const float filtered =
        decimBiquad2_[ch].process(decimBiquad1_[ch].process(sample));
    const float lpMix =
        juce::jlimit(0.0f, 1.0f, (lofi - kLofiBypassThreshold) / kLofiFilterFadeNorm);
    x = sample + lpMix * (filtered - sample);
    x = quantizeBits(x, lofi, channel);
    x = applyPostQuantLp(x, lofi, channel);
  }

  const int xfadeLen = holdCrossfadeSamples();
  if (holdCounter <= 0) {
    holdEvery = holdInterval(lofi);
    if (holdEvery > 1) {
      xfadeFrom = holdVal;
      holdVal = x;
      xfadeLeft = xfadeLen;
    } else {
      holdVal = x;
      xfadeLeft = 0;
    }
    holdCounter = holdEvery;
  }
  if (holdEvery > 1) {
    if (xfadeLeft > 0) {
      const float denom = static_cast<float>(xfadeLen);
      const float t = 1.0f - static_cast<float>(xfadeLeft) / denom;
      x = xfadeFrom + t * (holdVal - xfadeFrom);
      --xfadeLeft;
    } else {
      x = holdVal;
    }
  }
  --holdCounter;

  if (!std::isfinite(x)) {
    x = 0.0f;
  }
  sample = juce::jlimit(-kCeilingLinear, kCeilingLinear, x);
}

void MemphisGritDsp::delayDryToMatchWetLatency() noexcept {
  if (dryLatencySamples_ <= 0) {
    return;
  }
  const int numSamples = dryBuffer_.getNumSamples();
  const int numChannels = dryBuffer_.getNumChannels();
  for (int ch = 0; ch < numChannels; ++ch) {
    for (int i = 0; i < numSamples; ++i) {
      const float in = dryBuffer_.getSample(ch, i);
      dryLatencyDelay_.pushSample(ch, in);
      dryBuffer_.setSample(ch, i, dryLatencyDelay_.popSample(ch));
    }
  }
}

void MemphisGritDsp::process(juce::AudioBuffer<float>& buffer) {
  const int numSamples = buffer.getNumSamples();
  const int numChannels = buffer.getNumChannels();
  if (numSamples <= 0 || numChannels < 1) {
    return;
  }

  dryBuffer_.makeCopyOf(buffer, true);
  wetBuffer_.makeCopyOf(buffer, true);
  delayDryToMatchWetLatency();

  for (int i = 0; i < numSamples; ++i) {
    wetDriveStep_[static_cast<size_t>(i)] = driveSmooth_.process(driveTarget_);
    wetLofiStep_[static_cast<size_t>(i)] = lofiSmooth_.process(lofiTarget_);
    wetMidStep_[static_cast<size_t>(i)] = midSmooth_.process(midTarget_);
  }

  for (int ch = 0; ch < numChannels; ++ch) {
    float* w = wetBuffer_.getWritePointer(ch);
    float& hp = hpState_[static_cast<size_t>(ch)];
    for (int i = 0; i < numSamples; ++i) {
      const float mid = wetMidStep_[static_cast<size_t>(i)];
      float x = w[i];
      const float hpOut = x - hp;
      hp += hpSmoothAlpha_ * hpOut;
      w[i] = applyMidGrit(x + mid * hpOut * 0.35f, mid);
    }
  }

  juce::dsp::AudioBlock<float> wetBlock(wetBuffer_);
  wetBlock = wetBlock.getSubBlock(0, static_cast<size_t>(numSamples));
  juce::dsp::AudioBlock<float> upBlock = oversampling_->processSamplesUp(wetBlock);
  for (size_t ch = 0; ch < upBlock.getNumChannels(); ++ch) {
    auto* data = upBlock.getChannelPointer(ch);
    const size_t upLen = upBlock.getNumSamples();
    for (size_t i = 0; i < upLen; ++i) {
      const size_t baseIdx = i / kOsFactor;
      const float drive = wetDriveStep_[baseIdx];
      data[i] = softClip(data[i], drive);
    }
  }
  oversampling_->processSamplesDown(wetBlock);

  for (int ch = 0; ch < numChannels; ++ch) {
    float* w = wetBuffer_.getWritePointer(ch);
    for (int i = 0; i < numSamples; ++i) {
      const float lofi = wetLofiStep_[static_cast<size_t>(i)];
      runPostDecimationSample(w[i], lofi, ch);
    }
  }

  for (int i = 0; i < numSamples; ++i) {
    const float mix = mixSmooth_.process(mixTarget_);
    const float dryGain = 1.0f - mix;
    const float gain =
        juce::Decibels::decibelsToGain(gainSmooth_.process(outputGainDbTarget_));
    for (int ch = 0; ch < numChannels; ++ch) {
      const float dry = dryBuffer_.getSample(ch, i);
      const float wet = wetBuffer_.getSample(ch, i);
      float y = dry * dryGain + wet * mix;
      y *= gain;
      y = juce::jlimit(-kCeilingLinear, kCeilingLinear, y);
      buffer.setSample(ch, i, std::isfinite(y) ? y : 0.0f);
    }
  }
}