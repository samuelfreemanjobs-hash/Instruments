# Memphis Grit — elite pass 5 (dry/wet latency coherence)

Stacked on PR #222 (per-sample wet-path parameters).

## Weakest area chosen

**Wet/dry phase coherence at partial mix:** host PDC reports 4× oversampling group delay on the full output, but the dry bus in `MemphisGritDsp` was **not** delayed to match the wet chain. At 50% mix this caused measurable mid-band comb loss (offline 1.547 kHz probe).

Not in scope (already addressed in passes 1–4): saturation aliasing, lo-fi AA/smoothing, hold de-click, per-sample wet drive/lo-fi/mid.

## DSP change

- `juce::dsp::DelayLine` on the dry copy, delay = `getLatencySamples()` (same as oversampler latency).
- Dry and wet summed only after dry delay alignment.

## Measurement (offline, not DAW)

| Probe | Command |
|-------|---------|
| Mix 0.5 coherence | `MemphisGritElitePassBench --mix-half <wav>` @ 48 kHz, 4 s, 1.547 kHz tone |
| Mix ramp (220 Hz) | `MemphisGritElitePassBench --param-sweep <wav>` |
| CPU | `--cpu-only` (8000× 512-sample blocks) |
| Plots | `vst/MemphisGrit/tools/plot_dry_latency_pass.py` |

## Results (`metrics.json`)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Mix 0.5 tail RMS (1.547 kHz probe) | −14.33 dBFS | −11.94 dBFS | **+2.39 dB** |
| Mix 0.5 tone peak @ 1.547 kHz | −11.33 dBFS | −8.94 dBFS | **+2.39 dB** |
| Mix ramp partial (220 Hz, ~50% wet) | −5.47 dBFS | −5.33 dBFS | +0.14 dB |
| CPU @ 48 kHz, 512 samples | 166 µs (1.56% RT) | 174 µs (1.63% RT) | +~8 µs |