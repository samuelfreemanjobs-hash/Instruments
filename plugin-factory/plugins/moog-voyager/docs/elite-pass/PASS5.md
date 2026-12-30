# V Voyager — elite sound pass #5

**Stack base:** PR #238 (`cursor/vvoyager-elite-pass4-2975`)

## Weakest measurable area (post–pass #4 harness @ 48 kHz)

| Metric | Pass #4 (before) | Notes |
|--------|------------------|-------|
| `pulseAliasPeakDbfs` | +12.36 | Pass #1 PolyBLEP; still hottest spur on harness |
| **`sawAliasPeakDbfs`** | **+11.52** | **Default OSC1 waveform; no Fourier BL** |
| `triangleAliasPeakDbfs` | −37.10 | Fixed pass #4 |
| Zippers / scrape | &lt; −26 dBFS | Not limiting |

**Fix:** **band-limited saw** (Fourier partials for lead-range fundamentals; PolyBLEP fallback when partial count &gt; 48 to protect CPU on subs). Trap/phonk stacks lean on OSC1 saw for mids/highs — this pass targets that default path without revisiting pulse/triangle/filter zippers.

## Before / after (identical stress: OSC1 saw, MIDI 88, filter wide)

| Sample rate | `sawAliasPeakDbfs` pass #4 | pass #5 | Δ |
|-------------|---------------------------|---------|---|
| 44.1 kHz | (see `metrics_pass5_before.json` multi run) | see `metrics_pass5_after.json` | |
| 48 kHz | 11.5157 | 9.08033 | **−2.44 dB** |
| 96 kHz | — | 3.46545 | **−8.05 dB** vs pass #4 @ 48 kHz |

CPU @ 48 kHz / 512 (mono synth — no 16-voice engine):

| Load | pass #4 | pass #5 |
|------|---------|---------|
| `cpuPercentOneVoice` | 1.92% | ~4.2% (Fourier saw on lead fundamentals) |
| `cpuPercentTrapStackBlock` | — | ~3.5% (3 OSC + sub + noise + driven filter) |

**Honesty:** The 48 kHz alias gain is **audible but modest** (~2.4 dB on the FFT spur metric). The win is clearer at **96 kHz** and in sustained supersaw-style material where PolyBLEP folds harshly. This is **not** a brightness or attack-softening change.

## Artifacts

Committed under `docs/elite-pass/VVoyager/`:

- `metrics_pass5_before.json` / `metrics_pass5_after.json`
- `demo_saw_before.wav` (PR #238 render) / `demo_saw.wav`
- `saw_alias_compare.png` — `python3 docs/elite-pass/VVoyager/scripts/plot_saw.py`

## Regression test

`ctest -R VoyagerSawOscAlias` — processor render MIDI 88 must stay below pass #4 alias level.

## Reproduce

```bash
cd plugin-factory
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target VoyagerEliteMetrics VoyagerSawAliasTests
./build/plugins/moog-voyager/VoyagerEliteMetrics ../../docs/elite-pass/VVoyager
ctest --test-dir build -R Voyager --output-on-failure
```