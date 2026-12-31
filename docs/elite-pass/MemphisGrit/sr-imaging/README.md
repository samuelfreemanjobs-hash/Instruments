# Memphis Grit — elite pass 7 (96 kHz lo-fi imaging coherence)

Stacked on PR #241 (`cursor/memphis-grit-elite-pass6-quantize-df4a`).

## Weakest area chosen (measured offline)

Across 44.1 / 48 / 96 kHz on the **540 Hz lo-fi tone** (`MemphisGritElitePassBench --lofi-tone`, `applyLofiOnlyParams`), the **masked 8–16 kHz alias proxy** showed the largest gap at **96 kHz**:

| Sample rate | Alias proxy (before pass 7) |
|-------------|----------------------------|
| 44.1 kHz | −75.70 dBFS |
| 48 kHz | −77.48 dBFS |
| **96 kHz** | **−65.68 dBFS** |

**96 kHz vs 48 kHz spread: +11.81 dB** (more in-band junk at high host rates). Pass 6 improved SR-scaled hold and pre-quantize filtering but left **time-fixed 4-sample hold crossfades** and **no taming of post-crush HF** when `fs > 48 kHz`.

## DSP change

1. **SR-scaled hold crossfade**: length in samples = `round(4 · fs / 48000)` (same wall-clock fade as 48 kHz).
2. **Post-quantize one-pole** when `fs > 48 kHz`: cutoff = pre-quant cutoff × `48000/fs` per channel (zeros at 48 kHz and below).

## Results (`metrics.json`, Linux cloud agent)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Alias proxy @ 540 Hz, **48 kHz** | −77.48 dBFS | −77.48 dBFS | **0.0 dB** |
| Alias proxy @ 540 Hz, **96 kHz** | −65.68 dBFS | −75.03 dBFS | **−9.35 dB** |
| 96 kHz − 48 kHz spread | +11.81 dB | +2.45 dB | **−9.36 dB** |
| CPU phonk @ 48 kHz (512, 8k iters) | 195.3 µs | 185.6 µs | −9.7 µs |

Tooling: `MemphisGritElitePassBench`, `plot_quantize_imaging_pass.py`, `plot_elite_pass.py` alias proxy.

Peaks capped at `MemphisGritDsp::kCeilingLinear` (−0.5 dBFS).

## Artifacts

| File | Description |
|------|-------------|
| `baseline/lofi-540-*-before.wav` | Pass 6 head renders |
| `lofi-540-*-after.wav` | Pass 7 renders |
| `lofi-540-spectrum-48k.png` | 48 kHz overlay (flat — control) |
| `lofi-540-spectrum-96k.png` | 96 kHz before/after |
| `phonk-stress-after.wav` | Full wet phonk demo @ 48 kHz |
| `metrics.json` | Numbers above |
| `baseline/cpu-before.txt` / `cpu-after.txt` | Bench stdout |