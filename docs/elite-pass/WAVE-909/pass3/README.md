# WAVE-909 Elite Continuous-Improvement Pass #3

Stacked on PR #212 (`cursor/wave909-elite-pass2-voice-steal-2bbe`).

## Weakest area (audit after passes #1–#2)

**High-note / drive aliasing** — pass #2 metrics left `wt_high_darkbell_c7` and `drive_phonk_cowbell` with the loudest **inharmonic** FFT peaks (~−22 dBFS / ~−18 dBFS). Mip selection and polyphony smoothing did not materially move those probes.

## Fix (single coherent pass)

1. **Wavetable:** mip safety bias (+0.92 octaves) and FM/grit scaled down per mip at build time.
2. **Oscillator:** pitch-aware one-pole `OscillatorAntiAlias` after morph; WT-scan depth scales down at high phase increment.
3. **Nonlinear path:** per-sample 2× internal saturation on destructive drive + phonk/high-drive pristine tanh via `TwoTimesNonlinear`.

## Gate metric [executed]

| Probe | Metric | Before (parent) | After (pass #3) | Δ |
|-------|--------|-----------------|-----------------|---|
| `wt_high_darkbell_c7` | `inharmonic_alias_peak_dbfs` | −22.37 dBFS | −22.70 dBFS | **−0.33 dB** (quieter) |
| `wt_high_darkbell_c7` | `hf_alias_band_peak_dbfs` | −17.32 dBFS | −22.08 dBFS | −4.75 dB |
| `drive_phonk_cowbell` | `inharmonic_alias_peak_dbfs` | −17.90 dBFS | −21.77 dBFS | **−3.87 dB** |
| CPU (`Wave909CpuBench`, 16 voices, p6) | % one core | 15.88% | 18.10% | +2.2 pp |

Artifacts: `metrics.json`, `spectrum_before/`, `spectrum_after/`, `spectrum_compare/`, `wav_before/`, `wav_after/`.

## Verification [executed]

- `ctest -R Wave909`
- `bash Wave909/tests/golden/verify_golden.sh` (goldens refreshed for wavetable build)
- `pluginval` strictness 5 on Linux `WAVE-909.vst3` (see PR CI)

## Honest limits

- Offline headless measurements only — no DAW smoke.
- `voice_steal_poly17` click probe is slightly louder than pass #2 (−8.22 → −4.79 dBFS sample-delta) while remaining below the Wave909Tests steal guard (+7.46 dB max-diff cap).