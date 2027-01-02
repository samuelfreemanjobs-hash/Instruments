# WAVE-909 elite sound-quality pass

Base branch: `cursor/aftrdark-wave909-029a` (PR #42). This pass adds measurement tooling and targeted DSP fixes.

## Reproduce measurements

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target Wave909OfflineRender Wave909CpuBench
python3 docs/elite-pass/WAVE-909/measure_wave909.py before   # expects prior metrics snapshot
python3 docs/elite-pass/WAVE-909/measure_wave909.py after
```

Artifacts land under this directory: `wav_*`, `spectrum_*`, `metrics_*.json`. Summary table: [metrics.json](./metrics.json).

## What we found (measured)

1. **Offline render / goldens were silent** — `Wave909OfflineRender` did not copy audio into the capture buffer reliably; golden WAVs in git were zeroed. Fixed capture + delete-before-write. Goldens regenerated [executed].
2. **Wavetable aliasing at high pitch** — weakest intentional probe: high-note programs (`wt_high_metallic_c7`). Five mip levels selected from playback phase increment reduce harmonic folding [measured, marginal &lt;3 dB on inharmonic metric for most presets].
3. **Drive automation** — 20 ms smoothing on the drive parameter (matches cutoff/wt position smoothing) [implemented].

## Demo audio (≤10 s, normalized to −0.5 dBFS)

| File | Description |
|------|-------------|
| `wav_after/subzero_808.wav` | Sub-Zero 808 preset, C2 |
| `wav_after/drive_phonk_cowbell.wav` | Phonk cowbell preset |
| `wav_after/wt_high_metallic_c7.wav` | Metallic stab, C7 alias probe |

Spectrum PNGs: `spectrum_before/` vs `spectrum_after/` for the same scenario ids.

## CPU

`Wave909CpuBench`: 16-voice chord, program 6, 48 kHz / 512 — ~12.9% of one CPU core per instance [measured on Linux cloud VM].

## Honest gain summary

The inharmonic-alias FFT metric blends deliberate FM/grit with true aliasing. After this pass, **subzero_808** and **pluck_click** improved ~0.5 dB on that metric; **wt_high_metallic_c7** ~0.1 dB; bell-heavy presets were essentially flat. See `metrics.json` for full before/after numbers.