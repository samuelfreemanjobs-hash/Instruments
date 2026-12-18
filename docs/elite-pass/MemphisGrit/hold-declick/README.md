# Memphis Grit — elite pass 3 (sample-hold de-click)

## Area chosen

**Hard jumps on sample-hold plateaus** after bit-crush / decimation. Pass 2 added pre-decimation LP and smoother advancement; stationary and automated lo-fi still produced **full-scale hold edges** (HF splatter on 808/bell material).

## DSP

Four-sample linear crossfade whenever the hold stage latches a new quantized plateau (`kHoldCrossfadeSamples = 4`). Decimation rate and bit depth unchanged.

## Measurement (offline, not DAW)

| Probe | Command / settings |
|-------|-------------------|
| Hold edges | `MemphisGritElitePassBench --lofi-tone` @ 48 kHz, 4 s, 540 Hz, lo-fi 0.88 |
| Lo-fi automation | `--lofi-sweep` @ 220 Hz bass, 64-sample lo-fi ramps 0.05→0.95 (0.25–1.75 s) |
| CPU | 8000× `processBlock` (512 samples) after warm-up |
| Plots | `vst/MemphisGrit/tools/plot_hold_declick_pass.py` |

Peaks capped at `MemphisGritDsp::kCeilingLinear` (−0.5 dBFS) in bench WAV writer.

## Artifacts

| File | Role |
|------|------|
| `baseline/lofi-540-before.wav` | Pre-change stationary lo-fi stress |
| `lofi-540-after.wav` | Post-change |
| `baseline/lofi-sweep-before.wav` | Pre-change automation stress |
| `lofi-sweep-after.wav` | Post-change |
| `metrics.json` | Derivative / hold-edge proxies |
| `lofi-540-spectrum.png` / `lofi-sweep-spectrum.png` | Normalized spectra + Δ panel |