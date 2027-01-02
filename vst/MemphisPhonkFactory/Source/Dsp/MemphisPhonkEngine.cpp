#include "MemphisPhonkEngine.h"
#include "DrumPatternIO.h"
#include "PatternMidiExport.h"
#include "biquad.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <cmath>
#include <random>

namespace {
constexpr double kPi = 3.14159265358979323846;
/** Commercial export ceiling (DiskLordz drum factory). */
constexpr float kOneShotCeilingLin = 0.944060876285209f; // -0.5 dBFS

void removeDcInPlace(std::vector<float> &data) {
  if (data.empty()) {
    return;
  }
  double mean = 0.0;
  for (float s : data) {
    mean += static_cast<double>(s);
  }
  mean /= static_cast<double>(data.size());
  for (float &s : data) {
    s -= static_cast<float>(mean);
  }
}

/** Cosine fade last `fadeMs` to zero — prevents MPC/DAW chop clicks. */
void fadeTailToZero(std::vector<float> &data, double sampleRate, float fadeMs = 20.0f) {
  if (data.empty()) {
    return;
  }
  const int fadeSamples = std::max(8, static_cast<int>(sampleRate * static_cast<double>(fadeMs) / 1000.0));
  const int fadeStart = std::max(0, static_cast<int>(data.size()) - fadeSamples);
  for (int i = fadeStart; i < static_cast<int>(data.size()); ++i) {
    const float t =
        static_cast<float>(i - fadeStart) / static_cast<float>(std::max(1, fadeSamples - 1));
    const float gain = std::cos(0.5f * static_cast<float>(kPi) * t);
    data[static_cast<size_t>(i)] *= gain;
  }
}

void normalizePeakLocal(std::vector<float> &data, float targetPeak) {
  float peak = 0.0f;
  for (float s : data) {
    peak = std::max(peak, std::abs(s));
  }
  if (peak > 0.0f) {
    const float g = targetPeak / peak;
    for (float &s : data) {
      s *= g;
    }
  }
}

void finalizeOneShot(std::vector<float> &data, double sampleRate, float tailFadeMs = 20.0f) {
  removeDcInPlace(data);
  fadeTailToZero(data, sampleRate, tailFadeMs);
  removeDcInPlace(data);
  normalizePeakLocal(data, kOneShotCeilingLin * 0.995f);
}

/** Cross-platform guard for export contract (MSVC vs GCC float variance on noisy attacks). */
void limitMaxSampleStepFirst(std::vector<float> &data, int count, float maxStep) {
  const int lim = std::min(count, static_cast<int>(data.size()));
  for (int i = 1; i < lim; ++i) {
    float cur = data[static_cast<size_t>(i)];
    const float prev = data[static_cast<size_t>(i - 1)];
    const float d = cur - prev;
    if (d > maxStep) {
      cur = prev + maxStep;
    } else if (d < -maxStep) {
      cur = prev - maxStep;
    }
    data[static_cast<size_t>(i)] = cur;
  }
}

struct Rng {
  mutable std::mt19937 gen;
  explicit Rng(int64_t seed) : gen(static_cast<std::uint32_t>(seed)) {}
  float normal(float stddev) {
    std::normal_distribution<float> d(0.0f, stddev);
    return d(gen);
  }
};

float signf(float x) { return x >= 0.0f ? 1.0f : -1.0f; }

std::vector<float> upsample2xLinear(const std::vector<float> &in) {
  if (in.empty()) {
    return {};
  }
  std::vector<float> out(in.size() * 2, 0.0f);
  for (size_t i = 0; i + 1 < in.size(); ++i) {
    out[i * 2] = in[i];
    out[i * 2 + 1] = 0.5f * (in[i] + in[i + 1]);
  }
  out[(in.size() - 1) * 2] = in.back();
  if (in.size() > 1) {
    out[(in.size() - 1) * 2 + 1] = in.back();
  }
  return out;
}

std::vector<float> downsample2xPick(const std::vector<float> &in) {
  std::vector<float> out(in.size() / 2);
  for (size_t i = 0; i < out.size(); ++i) {
    out[i] = in[i * 2];
  }
  return out;
}
} // namespace

MemphisPhonkEngine::MemphisPhonkEngine(double sampleRate) : sampleRate_(sampleRate) {}

void MemphisPhonkEngine::setSettings(const Settings &s) { settings_ = s; }

MemphisPhonkEngine::Settings MemphisPhonkEngine::settingsFromDust(float dustMacro,
                                                                  int variationSeed) {
  Settings s;
  s.seed = 1000 + variationSeed * 7919LL;
  applyDustMacro(s, dustMacro);
  return s;
}

void MemphisPhonkEngine::applyDustMacro(Settings &s, float dust) {
  dust = juce::jlimit(0.0f, 1.0f, dust);
  s.dustMacro = dust;
  s.drive = 1.35f + dust * 3.2f;
  s.hissLevel = 0.0004f + dust * 0.014f;
  s.wowDepth = 6.0f + dust * 24.0f;
  s.bitDepth = dust > 0.72f ? 11 : 12;
}

float MemphisPhonkEngine::tanhNorm(float x, float drive) {
  return std::tanh(x * drive) / std::tanh(drive);
}

void MemphisPhonkEngine::normalizePeak(std::vector<float> &data, float targetPeak) {
  float peak = 0.0f;
  for (float s : data) {
    peak = std::max(peak, std::abs(s));
  }
  if (peak > 0.0f) {
    const float g = targetPeak / peak;
    for (float &s : data) {
      s *= g;
    }
  }
}

void MemphisPhonkEngine::addInPlace(std::vector<float> &dest, int offset,
                                    const std::vector<float> &src, float gain) {
  if (offset < 0) {
    return;
  }
  for (size_t i = 0; i < src.size(); ++i) {
    const int idx = offset + static_cast<int>(i);
    if (idx >= static_cast<int>(dest.size())) {
      break;
    }
    dest[static_cast<size_t>(idx)] += src[i] * gain;
  }
}

float MemphisPhonkEngine::lerp(float a, float b, float t) { return a + (b - a) * t; }

void MemphisPhonkEngine::filterLowpass(std::vector<float> &data, float cutoffHz, int order,
                                       double sampleRate) const {
  const double sr = sampleRate > 0.0 ? sampleRate : sampleRate_;
  const int stages = std::max(1, order / 2);
  for (int s = 0; s < stages; ++s) {
    DspBiquad bq;
    bq.setLowpass(static_cast<float>(sr), cutoffHz, 0.707f);
    for (float &x : data) {
      x = bq.process(x);
    }
  }
}

void MemphisPhonkEngine::filterHighpass(std::vector<float> &data, float cutoffHz, int order,
                                        double sampleRate) const {
  const double sr = sampleRate > 0.0 ? sampleRate : sampleRate_;
  const int stages = std::max(1, order / 2);
  for (int s = 0; s < stages; ++s) {
    DspBiquad bq;
    const float w0 = 6.28318530718f * cutoffHz / static_cast<float>(sr);
    const float cosw0 = std::cos(w0);
    const float sinw0 = std::sin(w0);
    const float q = 0.707f;
    const float alpha = sinw0 / (2.0f * q);
    const float a0 = 1.0f + alpha;
    bq.b0 = ((1.0f + cosw0) * 0.5f) / a0;
    bq.b1 = (-(1.0f + cosw0)) / a0;
    bq.b2 = bq.b0;
    bq.a1 = (-2.0f * cosw0) / a0;
    bq.a2 = (1.0f - alpha) / a0;
    for (float &x : data) {
      x = bq.process(x);
    }
  }
}

std::vector<float> MemphisPhonkEngine::cassetteFxAtRate(std::vector<float> audio, float drive,
                                                        int bitDepth, float hissLevel,
                                                        float lpfCutoff, float preTanhLowpassHz,
                                                        double sampleRate) const {
  if (preTanhLowpassHz > 200.0f) {
    filterLowpass(audio, preTanhLowpassHz, 2, sampleRate);
  }
  Rng rng(settings_.seed != 0 ? settings_.seed : 1337);
  const float steps = static_cast<float>(1 << (std::min(bitDepth, 15) - 1));
  float hissSmooth = 0.0f;
  for (float &x : audio) {
    x = tanhNorm(x, drive);
    if (bitDepth < 16) {
      const float crushed = std::round(x * steps) / steps;
      x = crushed * 0.9f + x * 0.1f;
    }
    hissSmooth = hissSmooth * 0.965f + rng.normal(hissLevel * 1.35f) * 0.035f;
    const float hissGain = juce::jlimit(0.0f, 1.0f, std::abs(x) * 12.0f);
    x += hissSmooth * hissGain;
  }
  filterLowpass(audio, lpfCutoff, 2, sampleRate);
  normalizePeakLocal(audio, kOneShotCeilingLin * 0.995f);
  return audio;
}

std::vector<float> MemphisPhonkEngine::cassetteFx(std::vector<float> audio, float drive,
                                                  int bitDepth, float hissLevel, float lpfCutoff,
                                                  float preTanhLowpassHz) const {
  return cassetteFxAtRate(std::move(audio), drive, bitDepth, hissLevel, lpfCutoff, preTanhLowpassHz,
                          sampleRate_);
}

std::vector<float> MemphisPhonkEngine::generateKick(float duration, float startFreq, float endFreq,
                                                    float punch) const {
  if (settings_.tightenToLoop && settings_.tightenBpm > 1.0f) {
    duration = std::min(duration, 48.0f / settings_.tightenBpm);
  }
  Rng rng(settings_.seed != 0 ? settings_.seed + 1 : 4242);
  const int n = static_cast<int>(sampleRate_ * duration);
  std::vector<float> kick(static_cast<size_t>(n), 0.0f);
  const double sr = sampleRate_;
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sr);
    const double phase =
        2.0 * kPi *
        (static_cast<double>(endFreq) * static_cast<double>(t) +
         (static_cast<double>(startFreq) - static_cast<double>(endFreq)) *
             (1.0 - std::exp(-static_cast<double>(punch) * static_cast<double>(t))) /
             static_cast<double>(punch));
    const float body = static_cast<float>(std::sin(phase));
    const float clickGate = 1.0f - std::exp(-t * 12000.0f);
    const float click = rng.normal(0.3f) * std::exp(-t * 140.0f) * clickGate;
    const float amp = std::exp(-t * 5.5f);
    kick[static_cast<size_t>(i)] = (body + click) * amp;
  }
  auto out = cassetteFx(std::move(kick), 3.0f, 12, settings_.hissLevel, 7500.0f, 5800.0f);
  finalizeOneShot(out, sampleRate_);
  return out;
}

std::vector<float> MemphisPhonkEngine::generateSnare(float duration, float toneFreq) const {
  float decayScale = 1.0f;
  if (settings_.tightenToLoop && settings_.tightenBpm > 1.0f) {
    decayScale = juce::jmax(0.65f, settings_.tightenBpm / 120.0f);
    duration = std::min(duration, 36.0f / settings_.tightenBpm);
  }
  Rng rng(settings_.seed != 0 ? settings_.seed + 2 : 5151);
  const int n = static_cast<int>(sampleRate_ * duration);
  std::vector<float> bodyLayer(static_cast<size_t>(n), 0.0f);
  std::vector<float> noiseLayer(static_cast<size_t>(n), 0.0f);
  std::vector<float> noise(static_cast<size_t>(n), 0.0f);
  for (int i = 0; i < n; ++i) {
    noise[static_cast<size_t>(i)] = rng.normal(1.0f);
  }
  filterHighpass(noise, 1200.0f, 2);
  filterLowpass(noise, 7200.0f, 2);

  const double sr = sampleRate_;
  const double tone = static_cast<double>(toneFreq);
  const double pitchDrop = 90.0;
  const double pitchTau = 45.0;
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sr);
    const double phase =
        2.0 * kPi *
        (tone * static_cast<double>(t) +
         pitchDrop * (1.0 - std::exp(-pitchTau * static_cast<double>(t))) / pitchTau);
    const float bodyOsc = std::tanh(static_cast<float>(std::sin(phase)) * 1.15f);
    const float envBody = std::exp(-t * 18.0f * decayScale);
    const float bodyOnset = 1.0f - std::exp(-t * 14500.0f);
    const float wireOnset = 1.0f - std::exp(-t * 7800.0f);
    bodyLayer[static_cast<size_t>(i)] = bodyOsc * envBody * bodyOnset;
    const float envWire = std::exp(-t * 12.0f * decayScale);
    noiseLayer[static_cast<size_t>(i)] = noise[static_cast<size_t>(i)] * envWire * wireOnset;
  }
  filterLowpass(bodyLayer, 5400.0f, 2);
  filterHighpass(noiseLayer, 1800.0f, 2);

  std::vector<float> snare(static_cast<size_t>(n), 0.0f);
  for (int i = 0; i < n; ++i) {
    snare[static_cast<size_t>(i)] =
        bodyLayer[static_cast<size_t>(i)] * 0.62f + noiseLayer[static_cast<size_t>(i)] * 0.88f;
  }
  const int preFxFade = std::max(8, static_cast<int>(sampleRate_ * 0.0028)); // 2.8 ms pre-saturation
  for (int i = 0; i < preFxFade && i < n; ++i) {
    const float g = static_cast<float>(i) / static_cast<float>(preFxFade - 1);
    const float win = 0.5f - 0.5f * std::cos(static_cast<float>(kPi) * g);
    snare[static_cast<size_t>(i)] *= win;
  }
  for (float &x : snare) {
    x = std::tanh(x * 1.06f) * 0.95f;
  }
  filterLowpass(snare, 5600.0f, 2);
  const double sr2 = sampleRate_ * 2.0;
  auto hi = upsample2xLinear(snare);
  filterLowpass(hi, static_cast<float>(sampleRate_ * 0.42), 2, sr2);
  hi = cassetteFxAtRate(std::move(hi), 2.12f, 16, settings_.hissLevel * 0.88f, 9000.0f, 6100.0f,
                        sr2);
  filterLowpass(hi, static_cast<float>(sampleRate_ * 0.44), 2, sr2);
  auto out = downsample2xPick(hi);
  const int attackFade =
      std::max(16, static_cast<int>(sampleRate_ * 0.0050)); // 5.0 ms cosine fade-in (post-FX)
  for (int i = 0; i < attackFade && i < static_cast<int>(out.size()); ++i) {
    const float g = static_cast<float>(i) / static_cast<float>(attackFade - 1);
    const float win = 0.5f - 0.5f * std::cos(static_cast<float>(kPi) * g);
    out[static_cast<size_t>(i)] *= win;
  }
  finalizeOneShot(out, sampleRate_);
  limitMaxSampleStepFirst(out, 256, 0.52f);
  normalizePeakLocal(out, kOneShotCeilingLin * 0.995f);
  return out;
}

std::vector<float> MemphisPhonkEngine::generateHihat(float duration, bool openHat) const {
  Rng rng(settings_.seed != 0 ? settings_.seed + 3 : 6161);
  if (openHat) {
    duration = 0.32f;
  }
  const int n = static_cast<int>(sampleRate_ * duration);
  std::vector<float> metal(static_cast<size_t>(n), 0.0f);
  std::vector<float> noise(static_cast<size_t>(n), 0.0f);
  for (int i = 0; i < n; ++i) {
    noise[static_cast<size_t>(i)] = rng.normal(0.5f);
  }
  filterLowpass(noise, 11500.0f, 2);
  filterHighpass(noise, 6500.0f, 2);

  const float freqs[] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
  const int numFreqs = 6;
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sampleRate_);
    float partials = 0.0f;
    for (int f = 0; f < numFreqs; ++f) {
      partials += std::sin(2.0f * static_cast<float>(kPi) * freqs[f] * t);
    }
    metal[static_cast<size_t>(i)] = std::tanh(partials * 1.35f);
  }
  filterLowpass(metal, 4800.0f, 2);

  const float onsetHz = openHat ? 9200.0f : 14000.0f;
  const float metalMix = openHat ? 0.34f : 0.42f;
  const float noiseMix = openHat ? 0.86f : 0.92f;
  const float decay = openHat ? 7.5f : 48.0f;

  std::vector<float> hat(static_cast<size_t>(n), 0.0f);
  for (size_t i = 0; i < hat.size(); ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sampleRate_);
    const float onset = 1.0f - std::exp(-t * onsetHz);
    const float env = onset * std::exp(-t * decay);
    const float metalSoft = std::tanh(metal[i] * (openHat ? 0.98f : 1.05f));
    hat[i] = (metalSoft * metalMix + noise[i] * noiseMix) * env;
  }
  filterLowpass(hat, openHat ? 9800.0f : 10200.0f, 2);
  const double preFxFadeMs = openHat ? 0.0034 : 0.0018;
  const int preFxFade = std::max(8, static_cast<int>(sampleRate_ * preFxFadeMs));
  for (int i = 0; i < preFxFade && i < n; ++i) {
    const float g = static_cast<float>(i) / static_cast<float>(preFxFade - 1);
    const float win = 0.5f - 0.5f * std::cos(static_cast<float>(kPi) * g);
    hat[static_cast<size_t>(i)] *= win;
  }
  if (openHat) {
    // Gentle bus softening before tape — open hats stay louder longer so saturation zippers more.
    for (float &x : hat) {
      x = std::tanh(x * 1.08f) * 0.94f;
    }
    filterLowpass(hat, 8800.0f, 2);
  }
  const float tapeDrive = openHat ? 1.48f : 1.68f;
  const float tapeLpf = openHat ? 10200.0f : 11000.0f;
  const float tapePreTanh = openHat ? 6200.0f : 7200.0f;
  auto out = cassetteFx(std::move(hat), tapeDrive, 16, settings_.hissLevel, tapeLpf, tapePreTanh);
  const double postAttackMs = openHat ? 0.0055 : 0.0035;
  const int attackFade = std::max(16, static_cast<int>(sampleRate_ * postAttackMs));
  for (int i = 0; i < attackFade && i < static_cast<int>(out.size()); ++i) {
    const float g = static_cast<float>(i) / static_cast<float>(attackFade - 1);
    const float win = 0.5f - 0.5f * std::cos(static_cast<float>(kPi) * g);
    out[static_cast<size_t>(i)] *= win;
  }
  finalizeOneShot(out, sampleRate_, openHat ? 42.0f : 20.0f);
  limitMaxSampleStepFirst(out, 256, openHat ? 0.54f : 0.62f);
  normalizePeakLocal(out, kOneShotCeilingLin * 0.995f);
  return out;
}

std::vector<float> MemphisPhonkEngine::generateCowbell(float duration, float rootFreq) const {
  const int n = static_cast<int>(sampleRate_ * duration);
  std::vector<float> bell(static_cast<size_t>(n), 0.0f);
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sampleRate_);
    const float osc1 = signf(std::sin(2.0f * static_cast<float>(kPi) * rootFreq * t));
    const float osc2 = signf(std::sin(2.0f * static_cast<float>(kPi) * (rootFreq * 1.481f) * t));
    bell[static_cast<size_t>(i)] = osc1 + osc2;
  }
  filterHighpass(bell, 900.0f, 2);
  filterLowpass(bell, 4200.0f, 2);
  for (size_t i = 0; i < bell.size(); ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sampleRate_);
    bell[i] *= std::exp(-t * 9.5f);
  }
  auto out = cassetteFx(std::move(bell), 2.6f, 12, settings_.hissLevel, 8000.0f);
  finalizeOneShot(out, sampleRate_);
  return out;
}

std::vector<float> MemphisPhonkEngine::generateDrumLoop(float bpm, int bars, float swing,
                                                        const DrumPattern &pattern) const {
  const float beatDur = 60.0f / bpm;
  const float stepDur = beatDur / 4.0f;
  const int totalSteps = bars * 16;
  const int totalSamples = static_cast<int>((totalSteps * stepDur + 0.5) * sampleRate_);
  std::vector<float> loop(static_cast<size_t>(totalSamples), 0.0f);

  const auto kick = generateKick();
  const auto snare = generateSnare();
  const auto ch = generateHihat(0.09f, false);
  const auto oh = generateHihat(0.09f, true);

  for (int step = 0; step < totalSteps; ++step) {
    const int barStep = step % 16;
    const float swingOffset = (step % 2 == 1) ? (stepDur * swing) : 0.0f;
    const int pos = static_cast<int>((step * stepDur + swingOffset) * sampleRate_);

    if (pattern.stepOpenHat(barStep)) {
      addInPlace(loop, pos, oh, 0.55f);
    } else {
      const float vel = (step % 2 == 0) ? 0.55f : 0.35f;
      addInPlace(loop, pos, ch, vel);
    }
    if (pattern.stepKick(barStep)) {
      addInPlace(loop, pos, kick, 0.95f);
    }
    if (pattern.stepSnare(barStep)) {
      addInPlace(loop, pos, snare, 0.90f);
    }
  }

  const int exactLen = static_cast<int>(totalSteps * stepDur * sampleRate_);
  if (exactLen < static_cast<int>(loop.size())) {
    loop.resize(static_cast<size_t>(exactLen));
  }

  return cassetteFx(applyWowFlutter(loop), 2.4f, settings_.bitDepth, settings_.hissLevel + 0.001f,
                    8800.0f);
}

std::vector<float> MemphisPhonkEngine::applyWowFlutter(const std::vector<float> &loop) const {
  std::vector<float> wobbled(loop.size());
  for (size_t i = 0; i < loop.size(); ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(sampleRate_);
    const float wobble =
        std::sin(2.0f * static_cast<float>(kPi) * 1.8f * t) * settings_.wowDepth;
    const float srcIdx = static_cast<float>(i) + wobble;
    const int i0 = static_cast<int>(std::floor(srcIdx));
    const int i1 = std::min(i0 + 1, static_cast<int>(loop.size()) - 1);
    const float frac = srcIdx - static_cast<float>(i0);
    const int clamp0 = std::max(0, i0);
    wobbled[i] = lerp(loop[static_cast<size_t>(clamp0)], loop[static_cast<size_t>(i1)], frac);
  }
  return wobbled;
}

MemphisPhonkEngine::DrumLoopStems
MemphisPhonkEngine::generateDrumLoopStems(float bpm, int bars, float swing,
                                            const DrumPattern &pattern, bool processMixFx) const {
  const float beatDur = 60.0f / bpm;
  const float stepDur = beatDur / 4.0f;
  const int totalSteps = bars * 16;
  const int exactLen = static_cast<int>(totalSteps * stepDur * sampleRate_);

  DrumLoopStems stems;
  stems.kick.assign(static_cast<size_t>(exactLen), 0.0f);
  stems.snare.assign(static_cast<size_t>(exactLen), 0.0f);
  stems.hats.assign(static_cast<size_t>(exactLen), 0.0f);
  stems.mix.assign(static_cast<size_t>(exactLen), 0.0f);

  const auto kick = generateKick();
  const auto snare = generateSnare();
  const auto ch = generateHihat(0.09f, false);
  const auto oh = generateHihat(0.09f, true);

  for (int step = 0; step < totalSteps; ++step) {
    const int barStep = step % 16;
    const float swingOffset = (step % 2 == 1) ? (stepDur * swing) : 0.0f;
    const int pos = static_cast<int>((step * stepDur + swingOffset) * sampleRate_);

    if (pattern.stepOpenHat(barStep)) {
      addInPlace(stems.hats, pos, oh, 0.55f);
    } else {
      const float vel = (step % 2 == 0) ? 0.55f : 0.35f;
      addInPlace(stems.hats, pos, ch, vel);
    }
    if (pattern.stepKick(barStep)) {
      addInPlace(stems.kick, pos, kick, 0.95f);
    }
    if (pattern.stepSnare(barStep)) {
      addInPlace(stems.snare, pos, snare, 0.90f);
    }
  }

  for (int i = 0; i < exactLen; ++i) {
    stems.mix[static_cast<size_t>(i)] =
        stems.kick[static_cast<size_t>(i)] + stems.snare[static_cast<size_t>(i)] +
        stems.hats[static_cast<size_t>(i)];
  }

  if (processMixFx) {
    stems.mix = cassetteFx(applyWowFlutter(stems.mix), 2.4f, settings_.bitDepth,
                           settings_.hissLevel + 0.001f, 8800.0f);
  }
  return stems;
}

bool MemphisPhonkEngine::writeMonoWav(const juce::File &file, const std::vector<float> &samples,
                                      double sampleRate) {
  juce::AudioBuffer<float> buffer(1, static_cast<int>(samples.size()));
  buffer.copyFrom(0, 0, samples.data(), static_cast<int>(samples.size()));
  std::unique_ptr<juce::FileOutputStream> out(file.createOutputStream());
  if (!out) {
    return false;
  }
  juce::WavAudioFormat wav;
  std::unique_ptr<juce::AudioFormatWriter> writer(
      wav.createWriterFor(out.get(), sampleRate, 1, 16, {}, 0));
  if (!writer) {
    return false;
  }
  out.release();
  return writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples());
}

namespace {
bool exportLoopWav(const MemphisPhonkEngine &engine, const juce::File &kitDir, float bpm,
                   const PackExportOptions &opts, double sampleRate) {
  const juce::String name =
      "Memphis_Loop_" + juce::String(juce::roundToInt(bpm)) + "BPM.wav";
  const juce::File dest = kitDir.getChildFile(name);
  if (dest.existsAsFile()) {
    return true;
  }
  return MemphisPhonkEngine::writeMonoWav(
      dest, engine.generateDrumLoop(bpm, opts.bars, opts.swing, opts.pattern), sampleRate);
}
} // namespace

juce::String MemphisPhonkEngine::writePackManifest(const juce::File &kitDir,
                                                     const PackExportOptions &opts,
                                                     const Settings &settings) {
  auto *root = new juce::DynamicObject();
  root->setProperty("schema", "memphis_phonk_pack/v1");
  root->setProperty("pack_id", juce::Uuid().toString());
  root->setProperty("lane", "memphis_phonk");
  root->setProperty("tagline", "Never the same pack twice");
  root->setProperty("factory_sku", "MemphisPhonkFactory");
  root->setProperty("bpm", opts.primaryBpm);
  root->setProperty("bars", opts.bars);
  root->setProperty("swing", opts.swing);
  root->setProperty("seed", static_cast<juce::int64>(settings.seed));
  root->setProperty("dust", settings.dustMacro);
  root->setProperty("pattern",
                    juce::JSON::parse(DrumPatternIO::toJson(opts.pattern)));

  const juce::File readme = kitDir.getChildFile("README_MPC.txt");
  readme.replaceWithText(
      "Memphis Phonk MPC Pack\n"
      "Load one-shots into a Drum program; import Memphis_Loop_* into Sample Chop.\n"
      "Pattern MIDI: Memphis_Pattern.mid (16th grid, MPC swing).\n"
      "Stems folder: optional kick/snare/hat splits for mix.\n");

  const juce::File manifest = kitDir.getChildFile("PACK_MANIFEST.json");
  return manifest.replaceWithText(juce::JSON::toString(juce::var(root)))
             ? juce::String()
             : "Failed writing PACK_MANIFEST.json";
}

juce::String MemphisPhonkEngine::exportMpcKit(const juce::File &outputDirectory,
                                                const PackExportOptions &opts,
                                                bool wrapInMpcKitFolder) const {
  const juce::File kitDir =
      wrapInMpcKitFolder ? outputDirectory.getChildFile("Memphis_Phonk_MPC_Kit") : outputDirectory;
  if (!kitDir.createDirectory()) {
    return "Could not create directory: " + kitDir.getFullPathName();
  }

  for (int i = 1; i <= 4; ++i) {
    const juce::String idx = juce::String(i).paddedLeft('0', 2);
    const float kickStart = 125.0f + i * 8.0f;
    const float kickEnd = 42.0f + i * 2.0f;
  const float snareTone = 175.0f + i * 12.0f;
    const float cowFreq = 520.0f + i * 15.0f;

    if (!writeMonoWav(kitDir.getChildFile("Phonk_Kick_" + idx + ".wav"),
                      generateKick(0.55f, kickStart, kickEnd, 18.0f), sampleRate_)) {
      return "Failed writing kick " + idx;
    }
    if (!writeMonoWav(kitDir.getChildFile("Phonk_Snare_" + idx + ".wav"),
                      generateSnare(0.35f, snareTone), sampleRate_)) {
      return "Failed writing snare " + idx;
    }
    if (!writeMonoWav(kitDir.getChildFile("Phonk_ClosedHat_" + idx + ".wav"),
                      generateHihat(0.09f, false), sampleRate_)) {
      return "Failed writing closed hat " + idx;
    }
    if (!writeMonoWav(kitDir.getChildFile("Phonk_OpenHat_" + idx + ".wav"),
                      generateHihat(0.09f, true), sampleRate_)) {
      return "Failed writing open hat " + idx;
    }
    if (!writeMonoWav(kitDir.getChildFile("Phonk_Cowbell_" + idx + ".wav"),
                      generateCowbell(0.38f, cowFreq), sampleRate_)) {
      return "Failed writing cowbell " + idx;
    }
  }

  int loopFiles = 0;
  if (!exportLoopWav(*this, kitDir, opts.primaryBpm, opts, sampleRate_)) {
    return "Failed writing loop at " + juce::String(juce::roundToInt(opts.primaryBpm)) + " BPM";
  }
  ++loopFiles;

  if (opts.includeClassicTempos) {
    for (float bpm : {112.0f, 118.0f, 124.0f}) {
      if (std::abs(bpm - opts.primaryBpm) < 0.05f) {
        continue;
      }
      if (!exportLoopWav(*this, kitDir, bpm, opts, sampleRate_)) {
        return "Failed writing loop at " + juce::String(juce::roundToInt(bpm)) + " BPM";
      }
      ++loopFiles;
    }
  }

  if (opts.exportStems) {
    const auto stems = generateDrumLoopStems(opts.primaryBpm, opts.bars, opts.swing, opts.pattern,
                                             true);
    const juce::File stemDir = kitDir.getChildFile("Stems");
    stemDir.createDirectory();
    writeMonoWav(stemDir.getChildFile("Loop_Kick.wav"), stems.kick, sampleRate_);
    writeMonoWav(stemDir.getChildFile("Loop_Snare.wav"), stems.snare, sampleRate_);
    writeMonoWav(stemDir.getChildFile("Loop_Hats.wav"), stems.hats, sampleRate_);
    writeMonoWav(stemDir.getChildFile("Loop_Mix.wav"), stems.mix, sampleRate_);
  }

  if (opts.exportMidi) {
    PatternMidiExport::writePatternMidi(
        kitDir.getChildFile("Memphis_Pattern.mid"), opts.primaryBpm, opts.bars, opts.swing,
        opts.pattern);
  }

  if (opts.writeMpcManifest) {
    const juce::String manifestErr = writePackManifest(kitDir, opts, settings_);
    if (manifestErr.isNotEmpty()) {
      return manifestErr;
    }
  }

  const int total = 20 + loopFiles;
  return "Exported " + juce::String(total) + " WAVs + MPC meta (loop " +
         juce::String(juce::roundToInt(opts.primaryBpm)) + " BPM, " +
         juce::String(opts.bars) + " bars) → " + kitDir.getFullPathName();
}

juce::String MemphisPhonkEngine::exportBatchKits(const juce::File &parentDirectory, int count,
                                                 const PackExportOptions &opts) const {
  if (count < 1) {
    return "Batch count must be at least 1";
  }
  if (count > 64) {
    count = 64;
  }

  const auto stamp =
      juce::Time::getCurrentTime().formatted("%Y%m%d_%H%M%S");
  const juce::File batchRoot = parentDirectory.getChildFile("Memphis_Phonk_Batch_" + stamp);
  if (!batchRoot.createDirectory()) {
    return "Could not create batch folder: " + batchRoot.getFullPathName();
  }

  const auto saved = settings_;
  int exported = 0;
  for (int kit = 1; kit <= count; ++kit) {
    MemphisPhonkEngine variant(sampleRate_);
    auto s = saved;
    s.seed = saved.seed + kit * 104729;
    variant.setSettings(s);

    const juce::String kitName = "Kit_" + juce::String(kit).paddedLeft('0', 3);
    PackExportOptions kitOpts = opts;
    if (opts.batchBpmSweep && count > 1) {
      const float t = static_cast<float>(kit - 1) / static_cast<float>(count - 1);
      kitOpts.primaryBpm = opts.batchBpmFrom + (opts.batchBpmTo - opts.batchBpmFrom) * t;
    }
    const juce::String msg =
        variant.exportMpcKit(batchRoot.getChildFile(kitName), kitOpts, false);
    if (!msg.contains("Exported")) {
      return msg;
    }
    ++exported;
  }

  return "Batch exported " + juce::String(exported) + " kits (" +
         juce::String(exported * 23) + " WAVs) to " + batchRoot.getFullPathName();
}
