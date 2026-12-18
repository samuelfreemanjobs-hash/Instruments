#pragma once
/* Shared band-limited discontinuity helpers for mkII bass oscillators (uint32 phasor). */
#include <stdint.h>

static inline float logue_poly_blep(float t, float dt) {
  if (dt <= 0.0f) {
    return 0.0f;
  }
  if (t < dt) {
    const float x = t / dt;
    return x + x - x * x - 1.0f;
  }
  if (t > 1.0f - dt) {
    const float x = (t - 1.0f) / dt;
    return x * x + x + x + 1.0f;
  }
  return 0.0f;
}

static inline float logue_phase01(uint32_t phase) {
  return (float)((double)phase * (1.0 / 4294967296.0));
}

static inline float logue_dt01(uint32_t w) {
  return (float)((double)w * (1.0 / 4294967296.0));
}

/** Naive bipolar saw from phasor plus PolyBLEP at the wrap. */
static inline float logue_blep_saw(uint32_t phase, uint32_t w) {
  const float t = logue_phase01(phase);
  const float dt = logue_dt01(w);
  float y = (float)(int32_t)(phase >> 1) * (1.0f / 2147483648.0f);
  return y - logue_poly_blep(t, dt);
}

/** Variable-width pulse (-1..1) with PolyBLEP at both edges. */
static inline float logue_blep_pulse(uint32_t phase, uint32_t w, float width) {
  if (width < 0.05f) {
    width = 0.05f;
  }
  if (width > 0.95f) {
    width = 0.95f;
  }
  const float t = logue_phase01(phase);
  const float dt = logue_dt01(w);
  const uint32_t th = (uint32_t)(width * 4294967295.0f);
  float y = (phase < th) ? 1.0f : -1.0f;
  y += logue_poly_blep(t, dt);
  float tw = t - width;
  if (tw < 0.0f) {
    tw += 1.0f;
  }
  y -= logue_poly_blep(tw, dt);
  return y;
}

/** 50% square via pulse helper. */
static inline float logue_blep_square(uint32_t phase, uint32_t w) {
  return logue_blep_pulse(phase, w, 0.5f);
}

/** Continuous soft clip (no tanh); drive shapes amount of rounding. */
static inline float logue_soft_saturate(float x, float drive) {
  const float s = x * drive;
  return s / (1.0f + fabsf(s));
}

/**
 * Halfband-style 2× BLEP saw then mild saturation — band-limits waveshaping
 * that would otherwise fold (tanh on a naive saw).
 */
static inline float logue_blep_saw_soft_os2(uint32_t phase, uint32_t w, float drive) {
  const uint32_t wh = w >> 1;
  const float s =
      0.5f * (logue_blep_saw(phase, w) + logue_blep_saw(phase + wh, w));
  if (drive < 0.01f) {
    return s;
  }
  return logue_soft_saturate(s, drive);
}