# Plugg VA — elite sound pass evidence (stacked passes)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus (latest: continuous improvement pass #4)

**Filter resonance / self-oscillation frequency tracking** — pass #3 left ~5.4% self-osc peak error vs the mapped cutoff at high resonance (drive OS and parameter slew were already strong). Pass #4 replaces the elite filter core with a **JUCE-style TPT state-variable lowpass** (`R2` maps to the self-sustain edge at high resonance) and keeps the pass #3 integrator in `ZdfLowpass::pass3EliteProcess` for apples-to-apples offline A/B. The elite measurement FFT now uses proper bit-reversal so self-osc peaks are not mis-read.

Primary metric: `filter_resonance_tracking_delta_pct` (pass #3 error minus pass #4 error, percentage points). Self-osc spectrum PNG uses peak-normalized overlay plus a tail-RMS level note. Also regenerates all pass #1–#3 harness metrics for regression.

Earlier stacked work (still exercised by this harness):

1. **Drive aliasing** — PR #173 hold 2× tanh vs **JUCE equiripple half-band 2×/4×** (pitch-aware) on the production drive stage.
2. **Filter resonance (pass #2)** — hand-rolled ZDF feedback tuning (`legacyProcess`).
3. **Blockwise parameter zipper + note-on clicks (pass #3)** — macro slew, anti-click, smarter voice steal behind `SynthParams::smoothFilterCutoff`.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Summary + matrix aggregates + CPU + pass #4 filter tracking |
| `spectrum_filter_selfosc_before_after.png` | Self-osc FFT + delta panel |
| `demo_*_filter_selfosc_*.wav` | High-res ring-out demos (−0.5 dBFS peak) |
| `drive_matrix.json` / heatmap | Per-cell HF alias vs signal |
| `spectrum_*_before_after.png` | Drive, filter-env, cutoff-step panels from earlier passes |

## CPU

`cpu_us_per_sample_16v_3s` — Linux Release, 16-voice offline render.