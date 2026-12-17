# NTS-1 mkII bass — elite sound pass evidence

Host offline renders (48 kHz) via `tools/mkii/measure_elite_bass.py` — same `Osc::process` code as hardware units, stress preset (bright / max oscillators).

## Metrics

- **alias_inharmonic_db**: inharmonic FFT energy above 30 Hz vs energy at harmonic bins (higher = more audible aliasing).
- **cpu_ns_per_sample**: x86 host benchmark (relative only; mkII budget is per `Osc::process` at 64 frames).
- Peaks normalized to **−0.5 dBFS** on writes.

## Headline fix (this PR)

**Weakest:** `ensoniq_eps1_memphis_bass` wavetable morph — no pitch-aware smoothing (worst **+16.4 dB** inharmonic alias @ MIDI 48).

**Change:** pitch-tracked one-pole pre-filter on wavetable output + shared `logue_bandlimit.h` PolyBLEP on naive saw/pulse oscillators.

| Unit | Before (worst) | After (worst) | Note |
|------|----------------|---------------|------|
| ensoniq_eps1_memphis_bass | +16.37 dB @ 48 | 0.0 dB @ 60 | MIDI 48: +16.37 → **−30.31 dB** |
| prophet5_funk_rnb_bass | −24.46 dB @ 84 | −27.70 dB @ 84 | PolyBLEP @ high pitch |
| sh101_babyface_bass | +0.86 dB @ 84 | +0.83 dB @ 84 | small gain |

Listen: `before/` vs `after/` WAV folders per slug (`note_84.wav` for high-note checks).

## Follow-up pass (PR #188)

Renders: `followup-before/` → `followup-after/` (same stress preset, 1.25 s, FFT window from 0.35 s). Plots: `plots/*_followup.png` (shared linear dB axis, not normalized per trace). Summary: `followup-comparison.json`.

| Unit | Change | Worst inharmonic alias | CPU max (ns/sample) |
|------|--------|------------------------|---------------------|
| cardo_got_wings_gfunk | 2× PolyBLEP soft saw + pitch-scaled chorus | 16.83 dB @36 → **15.91 dB @36** | 90.1 → **77.1** |
| sh101_babyface_bass | PWM width slew, pitch-scaled FM, 2× soft saw | 0.83 dB @84 → **0.63 dB @84** | 48.6 → **56.3** (2× saw cost) |
| ensoniq_eps1_memphis_bass | `wt_lp_` reset on noteOn; CPU bucketing attempted, reverted | 4.75 dB @48 → **−19.7 dB @84** (metric worst note) | 25.7 → **26.1** (no reliable CPU win without alias loss) |