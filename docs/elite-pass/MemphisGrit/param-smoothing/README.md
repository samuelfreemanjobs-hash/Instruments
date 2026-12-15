# Memphis Grit — elite pass 2 (lo-fi decimation + parameter smoothing)

Stacked on PR #175 (drive oversampling / aliasing pass).

## Weakest area chosen

**Lo-fi decimation imaging on the wet path** (bit-crush + sample-hold at base rate after OS drive). The aliasing pass fixed tanh fold-back; offline re-measurement showed **8–16 kHz alias energy on a 540 Hz lo-fi stress tone** still ~10 dB hotter than the OS drive path residuals — the signature Memphis/phonk crunch lane.

Secondary fixes in the same pass:

- **Parameter smoothing:** advance drive/lo-fi/mid smoothers once per sample (was once per host block); per-sample wet/dry mix and output gain.
- **Hold stability:** refresh sample-hold interval only when the counter expires (safe with smoothed lo-fi).
- **Pre-decimation one-pole LP** (18 kHz → 2.8 kHz vs lo-fi) before quantize/hold to tame step aliasing.

## Measurement (offline, not DAW)

| Item | How |
|------|-----|
| Lo-fi stress | `MemphisGritElitePassBench --lofi-tone` @ 48 kHz, 4 s, 540 Hz, lo-fi 0.88, drive 0.18 |
| Mix automation | `--param-sweep`, 220 Hz tone, mix ramp 0→1 (64-sample host blocks) |
| Alias proxy | `plot_param_smoothing_pass.py` — 8–16 kHz RMS with harmonic masks |
| CPU | 8000× `processBlock` (512 samples) after 50 warm-up blocks |

## Results (see `metrics.json`)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Lo-fi 8–16 kHz alias proxy @ 540 Hz | −59.06 dBFS | −59.81 dBFS | **−0.74 dB** (lower = better) |
| Lo-fi 10–22 kHz band RMS | −60.73 dBFS | −62.07 dBFS | **−1.34 dB** |
| CPU @ 48 kHz, 512 samples | 99.7 µs (0.93% RT) | 107.2 µs (1.01% RT) | +7.5 µs |

Baselines captured from parent branch `cursor/memphis-grit-elite-aliasing-5233` DSP (`baseline/`).

## Artifacts

| File | Role |
|------|------|
| `baseline/lofi-540-before.wav` / `lofi-540-after.wav` | Lo-fi stress renders |
| `lofi-540-spectrum.png` | Before/after spectrum (dB, auto DR) |
| `baseline/param-sweep-before.wav` / `param-sweep-after.wav` | Mix ramp stress |
| `param-sweep-spectrum.png` | Spectrum + Δ panel |
| `phonk-stress-after.wav` | Full phonk multi-tone sanity (peaks ≤ −0.5 dBFS) |
| `metrics.json` | Numbers |
| `baseline/cpu-before.txt` / `cpu-after.txt` | Bench stdout |