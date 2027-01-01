# V Voyager — elite sound-quality passes

Commercial trap/phonk/drill focus: measurable DSP quality, not GUI.

## Pass #5 (Fourier saw @ high fundamentals)

**Band-limited saw for mid/high fundamentals.** After pass #4, the widest-open **saw** spur (OSC1 saw, MIDI 88, filter 18 kHz) remained the loudest core-oscillator alias metric (**+11.5 dBFS** inharmonic peak at 48 kHz) while triangle measured **−37 dBFS**. PolyBLEP alone was insufficient for the elite stress note; **Fourier saw** (matching triangle’s Nyquist-safe harmonic count) replaces PolyBLEP when fundamental **≥ 300 Hz**; bass stays PolyBLEP for CPU. Intended harmonics stay within **0.008 dB** of baseline at 48 kHz; the ~3160 Hz folded spur drops **~2.4 dB** at 44.1 / 48 / 96 kHz with no preset or level retune.

Plots: `saw_alias_compare.png` from `demo_saw_before_pass5.wav` / `demo_saw.wav`.

```bash
python3 docs/elite-pass/VVoyager/scripts/plot_saw.py
docs/elite-pass/VVoyager/scripts/run_multirate_metrics.sh docs/elite-pass/VVoyager pass5_after
```

Snapshots: [`metrics_pass5_before.json`](metrics_pass5_before.json) / [`metrics_pass5_after.json`](metrics_pass5_after.json).

| Rate | sawAliasPeakDbfs before → after | sawHarmonicPeakDbfs Δ |
|------|-------------------------------|----------------------|
| 44.1 kHz | 12.19 → 9.89 (~2.3 dB quieter spur) | −0.009 dB |
| 48 kHz | 11.52 → 9.08 (~2.4 dB) | −0.008 dB |
| 96 kHz | 6.11 → 3.47 (~2.6 dB) | −0.003 dB |

CPU one-voice @ 48 kHz / 512: **2.20% → 1.91%** (same harness; Fourier path only active for fundamentals ≥ 300 Hz on held MIDI 88).

**Caveat:** Absolute alias spur level remains **positive dBFS** on this wide-open saw stress (mixer tanh + Voyager drift still feed the nonlinear chain). This pass fixes oscillator generation, not full-chain OS — enable **2×/4× OS** for production renders when stacking bright saws.

## Pass #4 (triangle OSC + continuous mixer saturation)

**Band-limited triangle + click-free mixer drive.** After pass #3, the loudest remaining wide-open oscillator spur on **triangle** (OSC1 triangle, MIDI 85) was a naive ramp (`triangleAliasPeakDbfs` **−25.58 dBFS** with a corrected harness). **Fourier band-limited triangle** pulls that spur to **−37.10 dBFS** (**~11.5 dB** quieter alias energy). Mixer drive now **always** uses `tanh(x·d)/tanh(d)` (audit removed a **drive ≤ 1.02** bypass that caused a **~+2.4 dB** level step); `VoyagerMixerDriveContinuity` sweeps **0.99–1.05**. The metrics harness sends **noteOff**, **hard-resets** the mono voice, and **asserts** the measured fundamental matches each test MIDI note. CPU **0.75% → 1.92%** one-voice @ 48 kHz / 512.

Plots: `triangle_alias_compare.png` from `demo_triangle_before.wav` / `demo_triangle.wav`.

```bash
python3 docs/elite-pass/VVoyager/scripts/plot_triangle.py
```

Snapshots: [`metrics_pass4_before.json`](metrics_pass4_before.json) / [`metrics_pass4_after.json`](metrics_pass4_after.json).

## Pass #3 (filter scrape / resonance tracking)

**Smoothed resonance + cutoff-aware Q.** High-Q filter scrapes (resonance parked high while cutoff steps per buffer) were the next measurable smoothness defect after cutoff zipper fix. ~18 ms resonance smoothing plus mild Q taper as cutoff approaches Nyquist reduced peak consecutive-sample Δ on the scrape stress by **~0.29 dBFS** (`filterScrapeZipperDeltaDbfs` −22.94 → −23.22). Band-limited sub (odd harmonics) for fundamentals below 360 Hz and legato filter-envelope continuity improve bass/phonk retriggers without raising high-res peak levels.

Plots: `filter_scrape_compare.png` from `demo_filter_scrape_before.wav` / `demo_filter_scrape.wav`.

```bash
python3 docs/elite-pass/VVoyager/scripts/plot_filter_scrape.py
```

Snapshots: [`metrics_pass3_before.json`](metrics_pass3_before.json) / [`metrics_pass3_after.json`](metrics_pass3_after.json).

## Pass #2 (filter cutoff zipper)

**Smoothed ladder base cutoff.** After pass #1, alias spurs were still dominated by pulse/sub/saw; the largest remaining *smoothness* defect on automated filter sweeps was cutoff zipper. A ~22 ms multiplicative ramp on the base cutoff (before KB/env/LFO) reduced the peak consecutive-sample Δ during a resonant sweep by **~0.78 dB** (`cutoffZipperDeltaDbfs` −18.49 → −19.28 dBFS). Oscillator alias and CPU stayed flat; see [`metrics_pass2_before.json`](metrics_pass2_before.json) / [`metrics_pass2_after.json`](metrics_pass2_after.json).

Plots: `zipper_before.png` / `zipper_after.png` from `demo_zipper_before.wav` / `demo_zipper.wav`.

```bash
python3 docs/elite-pass/VVoyager/scripts/plot_zipper.py
```

## Pass #1 (this stack base PR)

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