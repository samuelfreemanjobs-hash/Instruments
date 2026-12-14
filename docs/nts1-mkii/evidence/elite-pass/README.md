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