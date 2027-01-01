#pragma once

#include <cmath>
#include <vector>

/** Offline fundamental estimate for 808-style kicks (after pitch envelope settles). */
namespace KickPitchMeasure {

constexpr float kPitchSettleStartSec = 0.32f;
constexpr float kPitchSettleEndSec = 0.48f;

inline float estimateFundamentalHz(const std::vector<float> &kick, double sampleRate) {
  const int i0 = static_cast<int>(sampleRate * static_cast<double>(kPitchSettleStartSec));
  const int i1 = static_cast<int>(sampleRate * static_cast<double>(kPitchSettleEndSec));
  if (i1 >= static_cast<int>(kick.size()) || i0 < 0 || i1 <= i0 + 4) {
    return 0.0f;
  }
  const int minLag = static_cast<int>(sampleRate / 120.0);
  const int maxLag = static_cast<int>(sampleRate / 35.0);
  if (maxLag <= minLag + 2) {
    return 0.0f;
  }

  auto corrAt = [&](int lag) -> double {
    double c = 0.0;
    for (int i = i0; i < i1 - lag; ++i) {
      c += static_cast<double>(kick[static_cast<size_t>(i)]) *
           static_cast<double>(kick[static_cast<size_t>(i + lag)]);
    }
    return c;
  };

  int bestLag = 0;
  double bestCorr = -1.0;
  for (int lag = minLag; lag <= maxLag; ++lag) {
    const double c = corrAt(lag);
    if (c > bestCorr) {
      bestCorr = c;
      bestLag = lag;
    }
  }
  if (bestLag <= 0) {
    return 0.0f;
  }

  double fractionalLag = static_cast<double>(bestLag);
  if (bestLag > minLag && bestLag < maxLag) {
    const double c0 = corrAt(bestLag);
    const double cm = corrAt(bestLag - 1);
    const double cp = corrAt(bestLag + 1);
    const double denom = cm - 2.0 * c0 + cp;
    if (std::abs(denom) > 1e-12) {
      fractionalLag += 0.5 * (cm - cp) / denom;
    }
  }
  return static_cast<float>(sampleRate / fractionalLag);
}

} // namespace KickPitchMeasure