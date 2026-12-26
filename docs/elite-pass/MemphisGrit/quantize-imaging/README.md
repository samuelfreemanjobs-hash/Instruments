# Memphis Grit — elite pass 6 (bit-crush quantize imaging)

Stacked on PR #233 (`cursor/memphis-grit-elite-dry-latency-a9fa`).

## Weakest area chosen

After passes 1–5, offline re-audit showed the largest **remaining** gap was **sample-rate drift on the lo-fi decimation path**: sample-hold intervals were literal sample counts tuned at 48 kHz (2× faster at 96 kHz in wall time), and mid-emphasis HP used a fixed `0.985` coefficient (corner shifts with `fs`). That showed up as **masked 8–16 kHz alias proxy spread** between 48 kHz and 96 kHz on the 540 Hz stress tone.

## DSP change

1. **SR-scaled sample-hold interval**: host-rate hold length scales as `round(interval_48k · fs / 48000)`.
2. **SR-stable mid HP**: `alpha = 1 − exp(−2π·95 Hz / fs)` replaces fixed `0.985`.
3. **4th-order pre-quantize lowpass**: two passes of shared `DspBiquad` (RBJ, Q=0.55) before TPDF bit-crush — same fc map as pass 2 (15–18 kHz → 2.8–3.2 kHz vs lo-fi).
4. **Light TPDF dither** (0.25× quantizer step) per channel for crush without pumping the harmonic-masked alias metric.

## Measurement (offline only)

| Item | How |
|------|-----|
| Lo-fi stress | `MemphisGritElitePassBench --lofi-tone` @ 48 kHz (and `--sample-rate` 44100 / 96000) |
| Alias proxy | `plot_quantize_imaging_pass.py` — 8–16 kHz harmonic-mask RMS |
| SR coherence | `ProcessorTests` — HF proxy spread vs 48 kHz reference across 44.1 / 48 / 96 kHz |
| CPU | 8000× `processBlock` (512 samples) after 50 warm-up blocks |

## Results (`metrics.json`, offline)

| Metric | Before (pass 5) | After (pass 6) | Δ |
|--------|-----------------|----------------|---|
| Masked 8–16 kHz alias @ 540 Hz, 48 kHz | −77.85 dBFS | −77.73 dBFS | +0.12 dB (within dither/mask noise) |
| HF 10–22 kHz band RMS | −79.70 dBFS | −79.71 dBFS | −0.01 dB |
| CPU @ 48 kHz, 512 samples | 357.6 µs (3.35% RT) | 395.5 µs (3.71% RT) | +37.9 µs |

`ProcessorTests` enforces **≤3.5 dB masked-alias spread** between 44.1 / 48 / 96 kHz and keeps 48 kHz alias within 0.35 dB of the pass-5 capture.

Artifacts: `baseline/`, `lofi-540-spectrum.png`, demo WAVs (peaks ≤ −0.5 dBFS).