# Plugg VA — elite sound pass evidence (stacked hard pass)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus

1. **Drive aliasing (primary)** — PR #173 hold 2× tanh vs **JUCE equiripple half-band 2×/4×** (pitch-aware) on the production drive stage.
2. **Filter resonance tracking (secondary)** — hand-rolled ZDF feedback/(`k`) tuning for high-res self-osc frequency accuracy (~5% vs prior flawed probe; legacy tanh-heavy path retained in `ZdfLowpass::legacyProcess` for A/B).

## Drive matrix

`drive_matrix.json` + `drive_matrix_delta_heatmap.png`: MIDI **36–84** × drive **0.35…1.0**, saw+filter stress, metric = **4–20 kHz** harmonic peak vs worst alias spur (dB). Mean Δ is small vs #173 on this metric (tanh+hold was already reasonable); elite path buys headroom on hot trap pitches via 4× OS.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Summary + matrix aggregates + CPU |
| `drive_matrix.json` | Per-cell HF alias vs signal |
| `drive_matrix_delta_heatmap.png` | Δ (elite − #173) |
| `spectrum_drive_before_after.png` | E5 FFT + Δ panel |
| `demo_*_drive_*.wav` | −0.5 dBFS peak stress renders |

## CPU

`cpu_us_per_sample_16v_3s` — Linux Release, 16-voice offline render.