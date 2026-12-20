# Memphis Grit — elite pass 4 (per-sample wet-path parameters)

Stacked on PR #213 (sample-hold de-click pass).

## Weakest area chosen

**Block-constant drive / lo-fi / mid on the wet chain** after pass 2 advanced smoothers once per host sample. Mix and output gain were already per-sample; saturation (4× OS tanh), bit-crush, and decimation still used the **last smoothed value in the block**, producing measurable HF zipper on fast drive automation (220 Hz Memphis bass + 64-sample drive ramps).

## DSP change

- Cache per-sample smoothed `drive`, `lofi`, and `mid` for the current host block.
- Mid emphasis: per-sample.
- 4× oversampled tanh: drive indexed per **base** host sample inside the upsampled block (unchanged OS block structure).
- Pre-decimation LP / quantize / hold: per-sample `lofi`.

## Measurement (offline)

| Probe | Command |
|-------|---------|
| Drive automation | `MemphisGritElitePassBench --drive-sweep <wav>` @ 48 kHz, 4 s |
| CPU | 8000× `processBlock` (512 samples) after warm-up |
| Plots | `vst/MemphisGrit/tools/plot_wet_params_pass.py` |

Peaks capped at `MemphisGritDsp::kCeilingLinear` (−0.5 dBFS) in bench WAV writer.

## Artifacts

| File | Role |
|------|------|
| `baseline/drive-sweep-before.wav` | Pre-change drive ramp stress |
| `drive-sweep-after.wav` | Post-change |
| `drive-sweep-spectrum.png` | Normalized spectrum + Δ panel |
| `metrics.json` | Derivative + 64-sample block-edge proxies |
| `baseline/cpu-before.txt` / `cpu-after.txt` | Bench stdout |

## Results (see `metrics.json`)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Drive ramp: block-edge max @ 64-sample host blocks | −11.05 dBFS | −11.34 dBFS | **−0.29 dB** (lower = better) |
| Drive ramp: block-edge RMS | −26.47 dBFS | −27.13 dBFS | **−0.67 dB** |
| CPU @ 48 kHz, 512 samples | 107.1 µs (1.00% RT) | 163.4 µs (1.53% RT) | +56 µs (still &lt;2% RT) |