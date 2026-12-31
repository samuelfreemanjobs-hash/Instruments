/**
 * Offline elite-pass metrics for MemphisPhonkEngine (DiskLordz Drum Factory).
 * Build: MemphisPhonkEliteMeasure (see CMakeLists.txt)
 * Usage: EliteMeasure [--json path] [--out-dir wav_dir]
 */
#include "Dsp/DrumPattern.h"
#include "Dsp/KickPitchMeasure.h"
#include "Dsp/MemphisPhonkEngine.h"
#include "Dsp/VoiceSpectralChecks.h"
#include <juce_core/juce_core.h>
#include <chrono>
#include <initializer_list>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr float kCeilingDbfs = -0.5f;
constexpr float kCeilingLin = 0.944060876285209f;

float peakAbs(const std::vector<float> &v) {
  float p = 0.0f;
  for (float s : v) {
    p = std::max(p, std::abs(s));
  }
  return p;
}

float dcMean(const std::vector<float> &v) {
  if (v.empty()) {
    return 0.0f;
  }
  double s = 0.0;
  for (float x : v) {
    s += x;
  }
  return static_cast<float>(s / static_cast<double>(v.size()));
}

float truePeak4x(const std::vector<float> &samples) {
  if (samples.size() < 2) {
    return peakAbs(samples);
  }
  float peak = 0.0f;
  for (size_t i = 0; i + 1 < samples.size(); ++i) {
    const float a = samples[i];
    const float b = samples[i + 1];
    for (int k = 0; k < 4; ++k) {
      const float t = static_cast<float>(k) / 4.0f;
      peak = std::max(peak, std::abs(a * (1.0f - t) + b * t));
    }
  }
  return peak;
}

float toDbfs(float linear) {
  return 20.0f * static_cast<float>(std::log10(linear + 1e-12f));
}

float tailClickLinear(const std::vector<float> &v, int tailSamples = 128) {
  if (v.empty()) {
    return 0.0f;
  }
  const int start = std::max(0, static_cast<int>(v.size()) - tailSamples);
  float mx = 0.0f;
  for (int i = start; i < static_cast<int>(v.size()); ++i) {
    mx = std::max(mx, std::abs(v[static_cast<size_t>(i)]));
  }
  return mx;
}

void hann(std::vector<float> &w) {
  const int n = static_cast<int>(w.size());
  for (int i = 0; i < n; ++i) {
    w[static_cast<size_t>(i)] =
        0.5f - 0.5f * static_cast<float>(std::cos(2.0 * kPi * i / std::max(1, n - 1)));
  }
}

/** Magnitude spectrum (linear) of real signal, size = n/2. */
std::vector<float> fftMag(const std::vector<float> &in) {
  const int n = static_cast<int>(in.size());
  std::vector<float> re(static_cast<size_t>(n), 0.0f);
  std::vector<float> im(static_cast<size_t>(n), 0.0f);
  std::vector<float> win(static_cast<size_t>(n), 1.0f);
  hann(win);
  for (int i = 0; i < n; ++i) {
    re[static_cast<size_t>(i)] = in[static_cast<size_t>(i)] * win[static_cast<size_t>(i)];
  }
  auto bitReverse = [](int x, int bits) {
    int y = 0;
    for (int i = 0; i < bits; ++i) {
      y = (y << 1) | (x & 1);
      x >>= 1;
    }
    return y;
  };
  const int bits = static_cast<int>(std::log2(static_cast<double>(n)));
  std::vector<float> re2(static_cast<size_t>(n));
  std::vector<float> im2(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    const int j = bitReverse(i, bits);
    re2[static_cast<size_t>(j)] = re[static_cast<size_t>(i)];
    im2[static_cast<size_t>(j)] = im[static_cast<size_t>(i)];
  }
  re = std::move(re2);
  im = std::move(im2);
  // Cooley-Tukey radix-2 DFT (n must be power of 2)
  for (int len = 2; len <= n; len <<= 1) {
    const float ang = -2.0f * static_cast<float>(kPi) / static_cast<float>(len);
    const float wlen_re = std::cos(ang);
    const float wlen_im = std::sin(ang);
    for (int i = 0; i < n; i += len) {
      float w_re = 1.0f;
      float w_im = 0.0f;
      for (int j = 0; j < len / 2; ++j) {
        const int u = i + j;
        const int v = u + len / 2;
        const float t_re = w_re * re[static_cast<size_t>(v)] - w_im * im[static_cast<size_t>(v)];
        const float t_im = w_re * im[static_cast<size_t>(v)] + w_im * re[static_cast<size_t>(v)];
        re[static_cast<size_t>(v)] = re[static_cast<size_t>(u)] - t_re;
        im[static_cast<size_t>(v)] = im[static_cast<size_t>(u)] - t_im;
        re[static_cast<size_t>(u)] += t_re;
        im[static_cast<size_t>(u)] += t_im;
        const float nw_re = w_re * wlen_re - w_im * wlen_im;
        w_im = w_re * wlen_im + w_im * wlen_re;
        w_re = nw_re;
      }
    }
  }
  std::vector<float> mag(static_cast<size_t>(n / 2), 0.0f);
  for (int k = 0; k < n / 2; ++k) {
    mag[static_cast<size_t>(k)] =
        std::sqrt(re[static_cast<size_t>(k)] * re[static_cast<size_t>(k)] +
                  im[static_cast<size_t>(k)] * im[static_cast<size_t>(k)]);
  }
  return mag;
}

/** Sum dBFS of bins from f0 to f1 Hz (approximate alias / HF leak metric). */
float bandEnergyDbfs(const std::vector<float> &samples, double sr, float f0, float f1) {
  int n = 1;
  while (n < static_cast<int>(samples.size())) {
    n <<= 1;
  }
  std::vector<float> buf(static_cast<size_t>(n), 0.0f);
  const int copy = std::min(n, static_cast<int>(samples.size()));
  for (int i = 0; i < copy; ++i) {
    buf[static_cast<size_t>(i)] = samples[static_cast<size_t>(i)];
  }
  const auto mag = fftMag(buf);
  const float binHz = static_cast<float>(sr) / static_cast<float>(n);
  double e = 0.0;
  double eAll = 0.0;
  for (size_t k = 1; k < mag.size(); ++k) {
    eAll += static_cast<double>(mag[k]) * static_cast<double>(mag[k]);
    const float f = static_cast<float>(k) * binHz;
    if (f >= f0 && f <= f1) {
      e += static_cast<double>(mag[k]) * static_cast<double>(mag[k]);
    }
  }
  if (eAll < 1e-30) {
    return -120.0f;
  }
  return 10.0f * static_cast<float>(std::log10(e / eAll + 1e-12));
}

struct VoiceMetrics {
  float peak_dbfs = -120.0f;
  float true_peak_dbfs = -120.0f;
  float dc = 0.0f;
  float tail_click_dbfs = -120.0f;
  float hf_15k_22k_dbfs = -120.0f;
};

VoiceMetrics analyzeVoice(const std::vector<float> &s, double sr) {
  VoiceMetrics m;
  const float pk = peakAbs(s);
  m.peak_dbfs = toDbfs(pk);
  m.true_peak_dbfs = toDbfs(truePeak4x(s));
  m.dc = dcMean(s);
  m.tail_click_dbfs = toDbfs(tailClickLinear(s));
  m.hf_15k_22k_dbfs = VoiceSpectralChecks::bandEnergyRelDb(s, sr, 15000.0f, 22000.0f);
  return m;
}

float maxAttackStep(const std::vector<float> &s) {
  return VoiceSpectralChecks::maxSampleStepFirst(s, 256);
}

std::string jsonEscape(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (c == '"') {
      o += "\\\"";
    } else {
      o += c;
    }
  }
  return o;
}

} // namespace

int main(int argc, char **argv) {
  std::string jsonPath;
  std::string outDir;
  double sr = 48000.0;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--json" && i + 1 < argc) {
      jsonPath = argv[++i];
    } else if (arg == "--out-dir" && i + 1 < argc) {
      outDir = argv[++i];
    } else if (arg == "--sample-rate" && i + 1 < argc) {
      sr = std::atof(argv[++i]);
    }
  }
  MemphisPhonkEngine engine(sr);
  auto settings = MemphisPhonkEngine::settingsFromDust(0.35f, 7);
  engine.setSettings(settings);

  const auto kick = engine.generateKick();
  const auto snare = engine.generateSnare();
  const auto hat = engine.generateHihat(0.09f, false);
  const auto openHat = engine.generateHihat(0.32f, true);
  const auto cow = engine.generateCowbell();

  const auto km = analyzeVoice(kick, sr);
  const auto sm = analyzeVoice(snare, sr);
  const auto hm = analyzeVoice(hat, sr);
  const auto ohm = analyzeVoice(openHat, sr);
  const auto cm = analyzeVoice(cow, sr);

  const float kickFund = KickPitchMeasure::estimateFundamentalHz(kick, sr);
  const float kickTargetEnd = 44.0f;
  const float kickPitchErrHz = std::abs(kickFund - kickTargetEnd);
  const float kickAttackStep = maxAttackStep(kick);
  const float snareAttackStep = maxAttackStep(snare);
  const float hatAttackStep = maxAttackStep(hat);
  const float openHatAttackStep = maxAttackStep(openHat);
  const float cowAttackStep = maxAttackStep(cow);

  float kickPeakSpreadDb = 0.0f;
  float worstKickPeakDb = -120.0f;
  float bestKickPeakDb = -120.0f;
  for (int i = 1; i <= 4; ++i) {
    const float kickStart = 125.0f + i * 8.0f;
    const float kickEnd = 42.0f + i * 2.0f;
    const auto k = engine.generateKick(0.55f, kickStart, kickEnd, 18.0f);
    const float pdb = toDbfs(peakAbs(k));
    if (i == 1) {
      worstKickPeakDb = bestKickPeakDb = pdb;
    } else {
      worstKickPeakDb = std::max(worstKickPeakDb, pdb);
      bestKickPeakDb = std::min(bestKickPeakDb, pdb);
    }
  }
  kickPeakSpreadDb = worstKickPeakDb - bestKickPeakDb;

  const auto t0 = std::chrono::steady_clock::now();
  constexpr int kLoopIters = 80;
  for (int i = 0; i < kLoopIters; ++i) {
    (void)engine.generateDrumLoop(140.0f, 2, 0.12f, DrumPattern::memphisClassic());
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double genMs =
      std::chrono::duration<double, std::milli>(t1 - t0).count() / static_cast<double>(kLoopIters);
  const auto probeLoop = engine.generateDrumLoop(140.0f, 2, 0.12f, DrumPattern::memphisClassic());
  const double realtimeSec = static_cast<double>(probeLoop.size()) / sr;
  const double cpuPercent = (genMs / 1000.0) / realtimeSec * 100.0;
  const float loopPeakDbfs = toDbfs(peakAbs(probeLoop));

  if (!outDir.empty()) {
    const float trimPeak = kCeilingLin * 0.995f;
    auto trim = [&](std::vector<float> v) {
      const float p = peakAbs(v);
      if (p > 1e-9f) {
        const float g = trimPeak / p;
        for (float &s : v) {
          s *= g;
        }
      }
      return v;
    };
    MemphisPhonkEngine::writeMonoWav(juce::File(outDir).getChildFile("demo_kick.wav"), trim(kick),
                                     sr);
    MemphisPhonkEngine::writeMonoWav(juce::File(outDir).getChildFile("demo_hat.wav"), trim(hat),
                                     sr);
    MemphisPhonkEngine::writeMonoWav(juce::File(outDir).getChildFile("demo_open_hat.wav"),
                                     trim(openHat), sr);
    MemphisPhonkEngine::writeMonoWav(juce::File(outDir).getChildFile("demo_cowbell.wav"),
                                     trim(cow), sr);
    MemphisPhonkEngine::writeMonoWav(juce::File(outDir).getChildFile("demo_snare.wav"), trim(snare),
                                     sr);
    const auto loop = engine.generateDrumLoop(140.0f, 2, 0.12f, DrumPattern::memphisClassic());
    std::vector<float> loopClip = loop;
  const int maxSamples = static_cast<int>(sr * 10.0);
    if (static_cast<int>(loopClip.size()) > maxSamples) {
      loopClip.resize(static_cast<size_t>(maxSamples));
    }
    MemphisPhonkEngine::writeMonoWav(juce::File(outDir).getChildFile("demo_loop_140.wav"),
                                     trim(loopClip), sr);
  }

  const std::string json = std::string("{") + "\"sample_rate_hz\":" + std::to_string(static_cast<int>(sr)) +
                           "," +
                           "\"peak_ceiling_dbfs_target\":" + std::to_string(kCeilingDbfs) + "," +
                           "\"voices\":{"
                           "\"kick\":{\"peak_dbfs\":" +
                           std::to_string(km.peak_dbfs) + ",\"true_peak_dbfs\":" +
                           std::to_string(km.true_peak_dbfs) + ",\"dc\":" + std::to_string(km.dc) +
                           ",\"tail_click_dbfs\":" + std::to_string(km.tail_click_dbfs) +
                           ",\"hf_15k_22k_rel_db\":" + std::to_string(km.hf_15k_22k_dbfs) + "}," +
                           "\"snare\":{\"peak_dbfs\":" + std::to_string(sm.peak_dbfs) +
                           ",\"tail_click_dbfs\":" + std::to_string(sm.tail_click_dbfs) +
                           ",\"dc\":" + std::to_string(sm.dc) + ",\"hf_15k_22k_rel_db\":" +
                           std::to_string(sm.hf_15k_22k_dbfs) + "}," +
                           "\"closed_hat\":{\"peak_dbfs\":" + std::to_string(hm.peak_dbfs) +
                           ",\"hf_15k_22k_rel_db\":" + std::to_string(hm.hf_15k_22k_dbfs) +
                           ",\"tail_click_dbfs\":" + std::to_string(hm.tail_click_dbfs) + "}," +
                           "\"open_hat\":{\"peak_dbfs\":" + std::to_string(ohm.peak_dbfs) +
                           ",\"hf_15k_22k_rel_db\":" + std::to_string(ohm.hf_15k_22k_dbfs) +
                           ",\"tail_click_dbfs\":" + std::to_string(ohm.tail_click_dbfs) + "}," +
                           "\"cowbell\":{\"peak_dbfs\":" + std::to_string(cm.peak_dbfs) +
                           ",\"hf_15k_22k_rel_db\":" + std::to_string(cm.hf_15k_22k_dbfs) +
                           ",\"tail_click_dbfs\":" + std::to_string(cm.tail_click_dbfs) + "}" +
                           "}," + "\"kick_pitch\":{"
                           "\"measurement_window_sec\":[" +
                           std::to_string(KickPitchMeasure::kPitchSettleStartSec) + "," +
                           std::to_string(KickPitchMeasure::kPitchSettleEndSec) + "]," +
                           "\"estimated_fundamental_hz\":" + std::to_string(kickFund) +
                           ",\"target_end_hz\":" + std::to_string(kickTargetEnd) +
                           ",\"error_hz\":" + std::to_string(kickPitchErrHz) + "}," +
                           "\"kick_export_peak_spread_db\":" + std::to_string(kickPeakSpreadDb) +
                           ",\"loop_2bar_140_peak_dbfs\":" + std::to_string(loopPeakDbfs) + "," +
                           "\"cpu_percent_per_loop_48k\":{" +
                           "\"buffer_equivalent_samples\":512," +
                           "\"offline_generate_ms\":" + std::to_string(genMs) + "," +
                           "\"cpu_percent\":" + std::to_string(cpuPercent) + "}," +
                           "\"attack_max_sample_step_first_256\":{" +
                           "\"kick\":" + std::to_string(kickAttackStep) + ",\"snare\":" +
                           std::to_string(snareAttackStep) + ",\"closed_hat\":" +
                           std::to_string(hatAttackStep) + ",\"open_hat\":" +
                           std::to_string(openHatAttackStep) + ",\"cowbell\":" +
                           std::to_string(cowAttackStep) + "}" + "}";

  std::cout << json << '\n';
  if (!jsonPath.empty()) {
    std::ofstream f(jsonPath);
    f << json;
  }
  return 0;
}