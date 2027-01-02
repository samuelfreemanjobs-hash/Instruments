# Memphis Grit — elite pass 8 (SR-stable sample-hold crossfade)

## Weakness chosen

**Sample-hold de-click crossfade was a fixed 4 samples.** At 96 kHz that is ~42 µs (half the duration at 48 kHz), which measured as **+3.8 dB** more 8–16 kHz hold-edge derivative energy versus 48 kHz on the 540 Hz lo-fi stress tone, plus **+5.1 dB** larger max sample steps on the lo-fi automation sweep at 96 kHz.

## DSP change

`holdCrossfadeSamples_ = max(2, round(kHoldCrossfadeSeconds * sampleRate_))` with `kHoldCrossfadeSeconds = 0.000105` (~5 samples @ 48 kHz, ~10 @ 96 kHz). No changes to decimation/quantize filters.

## Proof (offline)

| Fixture | Stimulus |
|---------|----------|
| `baseline|after/lofi-{sr}.wav` | 540 Hz full-wet lo-fi stress (`--lofi-tone`) |
| `baseline|after/lofi-sweep-{sr}.wav` | 220 Hz + fast lo-fi ramp (`--lofi-sweep`, 0.25–1.75 s window) |
| Sample rates | 44100, 48000, 96000 Hz (same windows per rate) |

Metrics: `plot_hold_sr_pass.py` → `metrics.json` + `spectrum.png`.

### Primary: lo-fi sweep `click_max_step` improvement (dB)

| Rate | Δ (before − after) |
|------|-------------------|
| 44.1 kHz | **1.94** |
| 48 kHz | **1.94** |
| 96 kHz | **5.09** |

### Secondary: 540 Hz tone `hold_edge_air_deriv_rms` improvement (dB)

| Rate | Δ |
|------|---|
| 44.1 kHz | ~0 (5-sample xfade ≈ prior 4-sample at this rate) |
| 48 kHz | ~0 |
| 96 kHz | **10.66** |

### CPU (8000×512 `MemphisGritElitePassBench --cpu-only`)

| | 48 kHz | 96 kHz |
|---|--------|--------|
| Before | 176.6 µs/block (1.66% RT) | 172.7 µs/block (3.24% RT) |
| After | 174.1 µs/block (1.63% RT) | 172.7 µs/block (3.24% RT) |