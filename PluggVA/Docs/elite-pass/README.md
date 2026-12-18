# Plugg VA — elite sound pass evidence (stacked passes)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus (latest: continuous improvement pass #3)

**Blockwise parameter zipper + note-on clicks** — `PluginProcessor` still pushes cutoff/res/drive once per host buffer; per-block steps used to click. Pass #3 bundles **timbre hygiene** behind `SynthParams::smoothFilterCutoff` (default on):

- ~2.5 ms output anti-click ramp on note on / retrigger
- ~40 ms macro slew for cutoff / resonance / drive inside `Voice`
- ~18 ms slew on filter-env cutoff contribution only
- Smarter voice steal (quietest/releasing voice) with envelope-only retrigger (no drive-state hard reset)

Primary metric: `cutoff_step_zipper_delta_db` (HF block-edge jump, 64-sample host steps). Also captures note-on / steal regression guards.

Earlier stacked work (still exercised by this harness):

1. **Drive aliasing** — PR #173 hold 2× tanh vs **JUCE equiripple half-band 2×/4×** (pitch-aware) on the production drive stage.
2. **Filter resonance tracking** — hand-rolled ZDF feedback/(`k`) tuning for high-res self-osc (legacy path in `ZdfLowpass::legacyProcess` for A/B).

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