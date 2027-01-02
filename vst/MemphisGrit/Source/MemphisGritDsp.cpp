#include "MemphisGritDsp.h"

#include <cmath>

namespace {
constexpr float kSmoothMs = 12.0f;
constexpr float kGainSmoothMs = 15.0f;
constexpr float kHpCoeff = 0.985f;

float decimLpCoeff(float lofiNorm, double sampleRate) noexcept {
  if (lofiNorm <= 1.0e-5f || sampleRate <= 0.0) {
    return 0.0f;
  }
  const float fc = juce::jmap(lofiNorm, 18000.0f, 2800.0f);
  const float omega = juce::MathConstants<float>::twoPi * fc / static_cast<float>(sampleRate);
  return omega / (1.0f + omega);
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
  decimLpState_.assign(static_cast<size_t>(numChannels_), 0.0f);
  holdXfadeLeft_.assign(static_cast<size_t>(numChannels_), 0);
  holdXfadeFrom_.assign(static_cast<size_t>(numChannels_), 0.0f);
  wetDriveStep_.assign(static_cast<size_t>(juce::jmax(1, maxBlockSize)), 0.0f);
  wetLofiStep_.assign(static_cast<size_t>(juce::jmax(1, maxBlockSize)), 0.0f);
  wetMidStep_.assign(static_cast<size_t>(juce::jmax(1, maxBlockSize)), 0.0f);

  const float sr = static_cast<float>(sampleRate_);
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

  holdCrossfadeSamples_ =
      juce::jmax(2, static_cast<int>(std::lround(kHoldCrossfadeSeconds * sampleRate_)));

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
  std::fill(decimLpState_.begin(), decimLpState_.end(), 0.0f);
  std::fill(holdXfadeLeft_.begin(), holdXfadeLeft_.end(), 0);
  std::fill(holdXfadeFrom_.begin(), holdXfadeFrom_.end(), 0.0f);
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

float MemphisGritDsp::quantizeBits(float x, float lofiNorm) noexcept {
  if (lofiNorm <= 1.0e-5f) {
    return x;
  }
  const float bits = juce::jmap(lofiNorm, 16.0f, 5.0f);
  const float steps = std::pow(2.0f, bits - 1.0f);
  const float q = std::round(x * steps) / steps;
  return std::isfinite(q) ? q : 0.0f;
}

int MemphisGritDsp::holdInterval(float lofiNorm) noexcept {
  if (lofiNorm <= 1.0e-5f) {
    return 1;
  }
  return juce::jmax(1, static_cast<int>(std::lround(juce::jmap(lofiNorm, 1.0f, 48.0f))));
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

  const float lpA = decimLpCoeff(lofi, sampleRate_);
  float& lp = decimLpState_[static_cast<size_t>(channel)];

  float x = sample;
  if (lpA > 1.0e-6f) {
    lp += lpA * (x - lp);
    x = lp;
  }
  x = quantizeBits(x, lofi);

  if (holdCounter <= 0) {
    holdEvery = holdInterval(lofi);
    if (holdEvery > 1) {
      xfadeFrom = holdVal;
      holdVal = x;
      xfadeLeft = holdCrossfadeSamples_;
    } else {
      holdVal = x;
      xfadeLeft = 0;
    }
    holdCounter = holdEvery;
  }
  if (holdEvery > 1) {
    if (xfadeLeft > 0) {
      const float denom = static_cast<float>(holdCrossfadeSamples_);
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
      hp += kHpCoeff * hpOut;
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