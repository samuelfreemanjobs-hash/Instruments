# Plugg VA — elite sound pass evidence

Offline measurements (no DAW). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
```

## Focus area

**Nonlinear drive aliasing** on saturated trap leads — offline E5 stress (`drive = 0.88`, saw) showed the **lowest harmonic/alias ratio** versus polyBLEP-only, filter, CPU, and envelope-click probes. Shipped **2× oversampled tanh drive**, **ZDF cutoff coefficient slew** (~3.5 ms), and **exponential ADSR** to support plugg filter plucks without zipper clicks.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Numeric baseline / after metrics |
| `spectrum_filterzip_before_after.png` | FFT overlay (unsmoothed vs slewed cutoff) |
| `spectrum_drive_before_after.png` | FFT overlay (legacy vs 2× OS drive) |
| `demo_before_drive_legacy_E5_mono.wav` | Legacy drive stress render (−0.5 dBFS peak) |
| `demo_after_drive_oversampled_E5_mono.wav` | Oversampled drive stress render |
| `demo_before_filterzip_pluck_C4_mono.wav` | Pluck with hard-stepped filter cutoff |
| `demo_after_filterzip_pluck_C4_mono.wav` | Same patch with ~3.5 ms cutoff slew |

## CPU

Reported as `cpu_us_per_sample_16v_3s` in `measurements.json` — wall time for 16 held notes, 3 s, mono `SynthEngine::render`, Linux Release, single core.