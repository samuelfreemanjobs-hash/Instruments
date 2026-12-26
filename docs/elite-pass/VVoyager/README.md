# V Voyager — elite sound-quality pass

Commercial trap/phonk/drill focus: measurable DSP quality, not GUI.

## What we fixed (this PR)

**Pulse oscillator aliasing.** Factory patches use the Pulse wave for leads and stacked brass; it was the only core waveform without PolyBLEP anti-aliasing. Offline measurement showed a **~8.1 dB** reduction in the worst non-harmonic spur (`pulseAliasPeakDbfs` 26.74 → 18.63 dBFS) at 48 kHz with filter wide open. Sub-osc and saw metrics were secondary; sub-osc gained a matching PolyBLEP square (~0.4 dB on the same metric).

## Reproduce metrics

```bash
cd plugin-factory
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target VoyagerEliteMetrics
./build/plugins/moog-voyager/VoyagerEliteMetrics ../../docs/elite-pass/VVoyager
```

Committed numbers: [`metrics.json`](metrics.json) (before/after). Raw snapshots: `metrics_before.json`, `metrics_after.json`.

## Artifacts

| File | Purpose |
|------|---------|
| `demo_saw.wav` | Saw reference (MIDI 88), ≤1 s, peak ≤ −0.5 dBFS |
| `demo_pulse.wav` | Pulse stress (MIDI 76), post-fix render |
| `demo_sub.wav` | Sub-osc only (MIDI 40) |
| `spectrum_pulse_before.png` / `spectrum_pulse_after.png` | FFT magnitude plots |

Generate spectra:

```bash
python3 docs/elite-pass/VVoyager/scripts/plot_spectra.py
```

## Pass criteria checklist

- `ctest -R VoyagerPresetBank`
- `plugin-factory/scripts/factory.sh release` (Linux pluginval strictness 5)
- GitHub Actions `factory-windows-voyager` uploads `v-voyager-vst3-windows-x64`