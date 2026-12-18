#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

/** Shared offline metrics for elite-pass engine contracts (header-only). */
namespace VoiceSpectralChecks {

inline float maxSampleStepFirst(const std::vector<float> &samples, int count = 256) {
  float mx = 0.0f;
  const int lim = std::min(count, static_cast<int>(samples.size()));
  for (int i = 1; i < lim; ++i) {
    mx = std::max(mx, std::abs(samples[static_cast<size_t>(i)] - samples[static_cast<size_t>(i - 1)]));
  }
  return mx;
}

/** Relative band energy 15–22 kHz vs full spectrum (dB), same contract as EliteMeasure. */
inline float bandEnergyRelDb(const std::vector<float> &samples, double sampleRate, float f0,
                             float f1) {
  constexpr double kPi = 3.14159265358979323846;
  int n = 1;
  while (n < static_cast<int>(samples.size())) {
    n <<= 1;
  }
  std::vector<float> re(static_cast<size_t>(n), 0.0f);
  std::vector<float> im(static_cast<size_t>(n), 0.0f);
  for (int i = 0; i < n; ++i) {
    if (i < static_cast<int>(samples.size())) {
      const float w = 0.5f - 0.5f * static_cast<float>(std::cos(2.0 * kPi * i / std::max(1, n - 1)));
      re[static_cast<size_t>(i)] = samples[static_cast<size_t>(i)] * w;
    }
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
  for (int len = 2; len <= n; len <<= 1) {
    const float ang = -2.0f * static_cast<float>(kPi) / static_cast<float>(len);
    const float wlenRe = std::cos(ang);
    const float wlenIm = std::sin(ang);
    for (int i = 0; i < n; i += len) {
      float wRe = 1.0f;
      float wIm = 0.0f;
      for (int j = 0; j < len / 2; ++j) {
        const int u = i + j;
        const int v = u + len / 2;
        const float tRe = wRe * re[static_cast<size_t>(v)] - wIm * im[static_cast<size_t>(v)];
        const float tIm = wRe * im[static_cast<size_t>(v)] + wIm * re[static_cast<size_t>(v)];
        re[static_cast<size_t>(v)] = re[static_cast<size_t>(u)] - tRe;
        im[static_cast<size_t>(v)] = im[static_cast<size_t>(u)] - tIm;
        re[static_cast<size_t>(u)] += tRe;
        im[static_cast<size_t>(u)] += tIm;
        const float nwRe = wRe * wlenRe - wIm * wlenIm;
        wIm = wRe * wlenIm + wIm * wlenRe;
        wRe = nwRe;
      }
    }
  }
  const float binHz = static_cast<float>(sampleRate) / static_cast<float>(n);
  double eBand = 0.0;
  double eAll = 0.0;
  for (int k = 1; k < n / 2; ++k) {
    const double mag2 =
        static_cast<double>(re[static_cast<size_t>(k)] * re[static_cast<size_t>(k)] +
                            im[static_cast<size_t>(k)] * im[static_cast<size_t>(k)]);
    eAll += mag2;
    const float f = static_cast<float>(k) * binHz;
    if (f >= f0 && f <= f1) {
      eBand += mag2;
    }
  }
  if (eAll < 1e-30) {
    return -120.0f;
  }
  return 10.0f * static_cast<float>(std::log10(eBand / eAll + 1e-12));
}

} // namespace VoiceSpectralChecks