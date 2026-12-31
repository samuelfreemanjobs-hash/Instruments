#pragma once

#include "TrapForgePreset.h"

#include <vector>

namespace trapforge
{

/** Offline render one hit (mono) at `sampleRate` — layered kick / 808 glide / snare noise. */
std::vector<float> renderDrumMono (const TrapForgePreset& preset, double sampleRate, float velocity = 1.0f);

/** Pre–pass-2 snare (flat white noise) for elite before/after measurement. */
std::vector<float> renderSnareLegacyFlatNoise (const TrapForgePreset& preset, double sampleRate, float velocity = 1.0f);

/** Pre–pass-3 kick (naive oscillators + legacy tanh OS) for elite before/after measurement. */
std::vector<float> renderLayeredKickLegacy (const TrapForgePreset& preset, double sampleRate, float velocity = 1.0f);

/** Pre–pass-4 808 (base-rate glide osc + legacy tanh OS) for elite before/after measurement. */
std::vector<float> render808Legacy (const TrapForgePreset& preset, double sampleRate, float velocity = 1.0f);

/** Pass-4 reference (full-buffer 4× glide osc + 4× interp drive) for pass-5 CPU before/after. */
std::vector<float> render808Pass4Reference (const TrapForgePreset& preset, double sampleRate, float velocity = 1.0f);

/** Pass-5 stack snare (base-rate synth + legacy per-sample tanh OS) for pass-6 before/after. */
std::vector<float> renderSnarePass5Reference (const TrapForgePreset& preset, double sampleRate, float velocity = 1.0f);

} // namespace trapforge
