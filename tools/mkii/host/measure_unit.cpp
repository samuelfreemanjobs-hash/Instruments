// Host-side offline renderer for mkII bass Osc classes (x86 smoke / elite metrics).
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "osc.h"

static constexpr float kFs = 48000.0f;
static constexpr uint32_t kBlock = 64U;

static void primeOsc(Osc &osc) {
  osc.init(nullptr);
  osc.reset();
  osc.setHostCutoffRes(0.82f, 0.38f);
}

static void setAllParams(Osc &osc, int count, const int32_t *vals) {
  for (int i = 0; i < count; ++i) {
    osc.setParameter(static_cast<uint8_t>(i), vals[i]);
  }
}

static float measureDc(const std::vector<float> &x, size_t start) {
  double sum = 0.0;
  const size_t n = x.size() - start;
  for (size_t i = start; i < x.size(); ++i) {
    sum += x[i];
  }
  return static_cast<float>(sum / static_cast<double>(n));
}

static float peakAbs(const std::vector<float> &x) {
  float p = 0.0f;
  for (float s : x) {
    const float a = std::fabs(s);
    if (a > p) {
      p = a;
    }
  }
  return p;
}

static void applyPeakCeiling(std::vector<float> &x, float ceiling) {
  const float peak = peakAbs(x);
  if (peak <= 1e-12f) {
    return;
  }
  const float g = ceiling / peak;
  if (g < 1.0f) {
    for (float &s : x) {
      s *= g;
    }
  }
}

static float benchCpuNsPerSample(Osc &osc, uint8_t note) {
  const float w0 = osc_w0f_for_note(note, 0);
  osc.setPitch(w0);
  osc.noteOn(note, 100);
  std::vector<float> in(kBlock * 2U, 0.0f);
  std::vector<float> out(kBlock, 0.0f);
  const uint32_t total = static_cast<uint32_t>(kFs * 3.0f);
  uint32_t rendered = 0U;
  auto t0 = std::chrono::steady_clock::now();
  while (rendered < total) {
    const uint32_t frames = std::min(kBlock, total - rendered);
    osc.process(in.data(), out.data(), frames);
    rendered += frames;
  }
  auto t1 = std::chrono::steady_clock::now();
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
  return static_cast<float>(ns) / static_cast<float>(total);
}

int main(int argc, char **argv) {
  if (argc < 5) {
    std::fprintf(stderr,
                 "usage: %s <note> <seconds> <out.pcm> <param0> [param1..]\n",
                 argv[0]);
    return 2;
  }
  const uint8_t note = static_cast<uint8_t>(std::atoi(argv[1]));
  const float seconds = std::strtof(argv[2], nullptr);
  const char *outPath = argv[3];
  std::vector<int32_t> params;
  for (int i = 4; i < argc; ++i) {
    params.push_back(static_cast<int32_t>(std::strtol(argv[i], nullptr, 10)));
  }

  Osc oscBench;
  primeOsc(oscBench);
  if (!params.empty()) {
    setAllParams(oscBench, static_cast<int>(params.size()), params.data());
  }
  const float cpuNs = benchCpuNsPerSample(oscBench, note);

  Osc osc;
  primeOsc(osc);
  if (!params.empty()) {
    setAllParams(osc, static_cast<int>(params.size()), params.data());
  }

  const float w0 = osc_w0f_for_note(note, 0);
  osc.setPitch(w0);
  osc.noteOn(note, 110);

  const uint32_t totalFrames =
      static_cast<uint32_t>(seconds * kFs + 0.5f);
  std::vector<float> buf(totalFrames, 0.0f);
  std::vector<float> in(kBlock * 2U, 0.0f);
  uint32_t written = 0U;
  while (written < totalFrames) {
    const uint32_t frames = std::min(kBlock, totalFrames - written);
    osc.process(in.data(), buf.data() + written, frames);
    written += frames;
  }

  static constexpr float kCeiling = 0.9440608762859284f; // -0.5 dBFS
  applyPeakCeiling(buf, kCeiling);

  FILE *fp = std::fopen(outPath, "wb");
  if (!fp) {
    std::perror("fopen");
    return 1;
  }
  std::fwrite(buf.data(), sizeof(float), buf.size(), fp);
  std::fclose(fp);

  const size_t steady = static_cast<size_t>(kFs * 0.35f);
  const float dc = measureDc(buf, std::min(steady, buf.size()));

  std::printf(
      "{\"note\":%u,\"frames\":%u,\"dc\":%.8e,\"peak\":%.6f,"
      "\"cpu_ns_per_sample\":%.2f}\n",
      static_cast<unsigned>(note), totalFrames, dc, peakAbs(buf), cpuNs);
  return 0;
}
