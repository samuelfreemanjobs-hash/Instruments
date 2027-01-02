# Huckaby Pattern Engine — elite sound pass

Commercial timing and gain-stability pass for trap / phonk / drill workflow producers.

## What we measured

| Metric | Before | After | Source |
|--------|--------|-------|--------|
| Host transport phase error (max) | 375 ms | 0 ms | `HuckabyPatternEngine_EliteMeasure` |
| Internal 16th interval jitter (max) | 0 ms | 0 ms | measured |
| Master-gain zipper HF (2nd-deriv peak) | −11.3 dBFS | −12.2 dBFS | measured |
| CPU (median µs / 512 @ 48 kHz) | 2 | 2 | measured |

**Weakest area fixed:** host DAW transport alignment. With *Use internal transport* off, the engine previously reset to step 0 on play and never tracked `AudioPlayHead::timeInSamples`, so grooves could sit up to several 16th-notes off the host grid (375 ms max in our harness at 120 BPM, 48 kHz, 512 buffer, host start at 2.75× a 16th).

**Fix:** `syncSequencerFromHostTimeline()` on play-edge and at each processing block when slaved to the host; plus 25 ms linear master-gain smoothing to reduce automation zipper.

## Reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby before
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby post
python3 scripts/huckaby_elite_pass_plots.py
```

Artifacts: `metrics.json`, `metrics_compare.png`, spectrum PNGs, demo WAVs (≤10 s, peak ≤ −0.5 dBFS).

## Claims

- Timing improvement: **measured** (see `metrics.json`).
- Musicality of factory MIDI banks: **inferred** from existing pattern library; not re-judged in this pass.
- DAW manual testing: **not performed** (offline harness only).