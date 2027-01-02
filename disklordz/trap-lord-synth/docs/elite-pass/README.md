# Trap Lord Synth — elite sound pass evidence

Offline-only measurements (headless `TrapLordSynthRenderCLI`). No DAW listening claims.

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI
python3 -m pip install --user numpy matplotlib

# Before DSP change (checkout main voice DSP), then:
python3 tools/elite_pass_measure.py --tag baseline

# After DSP change:
python3 tools/elite_pass_measure.py --tag after --plot-against docs/elite-pass/wav/baseline
```

Metrics JSON: `metrics_baseline.json`, `metrics_after.json`. Demo WAVs under `wav/baseline` and `wav/after` (peak-normalized to −0.5 dBFS).

## Primary gate

`alias_residual_db` — inharmonic FFT energy not accounted for by harmonic partials of the probe note (lower is better for commercial alias cleanliness).