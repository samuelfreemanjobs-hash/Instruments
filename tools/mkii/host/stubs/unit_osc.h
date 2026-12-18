#pragma once
/* Minimal host shim — avoids ARM/CMSIS headers when measuring Osc DSP on x86. */
#include <math.h>
#include <stdint.h>

#include "processor.h"

#define param_10bit_to_f32(val) ((uint16_t)(val) * 9.77517106549365e-004f)

static inline float host_note_hz(uint8_t note) {
  return 440.0f * powf(2.0f, ((float)note - 69.0f) / 12.0f);
}

static inline float osc_w0f_for_note(uint8_t note, uint8_t mod) {
  const float f0 = host_note_hz(note);
  const float f1 = host_note_hz(note + 1);
  const float frac = (float)mod * (1.0f / 255.0f);
  const float hz = f0 + (f1 - f0) * frac;
  return hz * (1.0f / 48000.0f);
}