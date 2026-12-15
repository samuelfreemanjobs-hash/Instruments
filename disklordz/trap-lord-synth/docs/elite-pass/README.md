# Trap Lord Synth — elite sound pass evidence

Offline-only measurements (headless `TrapLordSynthRenderCLI`). No DAW listening claims.

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI
python3 -m pip install --user numpy matplotlib

# Before DSP change (parent voice on stacked branch), then:
python3 tools/elite_pass_measure.py --tag baseline

# After DSP change:
python3 tools/elite_pass_measure.py --tag after --plot-against docs/elite-pass/wav/baseline
```

Metrics JSON: `metrics_baseline.json`, `metrics_after.json`. Demo WAVs under `wav/baseline` and `wav/after` (peak-normalized to −0.5 dBFS).

## Areas scored (pick weakest defect, then fix)

| Area | Primary metric | Goal |
|------|----------------|------|
| Oscillator aliasing | `mean_alias_residual_db` | ≤ −32 dB |
| Envelope / voice clicks | `worst_click_onset_db` | ≤ −28 dB |
| Filter stability | `filter_runaway_peak_dbfs` | ≤ −8 dBFS |
| Analog drift character | `drift_sideband_db` | ≤ −42 dB |
| Parameter smoothing | `cutoff_zipper_db` | ≤ −50 dB |
| CPU | `cpu_ms_per_block_16voice` | ≤ 4.5 ms |
| Preset bank depth | `trap_phonk_depth_score` | ≥ 85 |

`tools/elite_pass_measure.py` prints `weakest_area` in each metrics JSON.