# Huckaby Pattern Engine — elite sound pass

Commercial timing and gain-stability pass for trap / phonk / drill workflow producers.

## Pass #1 (PR #181)

| Metric | Before | After | Source |
|--------|--------|-------|--------|
| Host transport phase error (max) | 375 ms | 0 ms | `HuckabyPatternEngine_EliteMeasure` |
| Internal 16th interval jitter (max) | 0 ms | 0 ms | measured |
| Master-gain zipper HF (2nd-deriv peak) | −11.3 dBFS | −12.2 dBFS | measured |
| CPU (median µs / 512 @ 48 kHz) | 2 | 2 | measured |

**Weakest area fixed:** host DAW transport alignment.

## Pass #2 (stacked on Pass #1)

| Metric | Before | After | Source |
|--------|--------|-------|--------|
| Trigger attack click (2nd-diff peak) | −14.0 dBFS | −15.9 dBFS | measured |
| Repitch alias spur (4–12 kHz vs fund, 2× speed) | −7.2 dBFS rel | −8.4 dBFS rel | measured |
| Master-gain zipper HF (2nd-deriv peak) | −12.2 dBFS | −30.3 dBFS | measured (attack smoothing on hot voices) |
| Factory MIDI seeds per track (max) | 12 | 14 | measured (curated phonk/trap) |
| CPU (median µs / 512 @ 48 kHz) | 2–3 | 2 | measured |

**Weakest area fixed:** voice trigger discontinuity and unfiltered 2× repitch (linear interpolation only).

**Fix:** Catmull–Rom resampling, lightweight anti-alias when `phaseIncrement > 1.02`, ~2 ms sine attack and ~0.75 ms release ramps per voice.

## Reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby before-pass2
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby post-pass2
python3 scripts/huckaby_elite_pass_plots.py
```

Artifacts: `metrics.json`, `metrics_compare.png`, spectrum PNGs, `demo_trap_hat_roll_{before,after}.wav` (≤10 s, peak ≤ −0.5 dBFS).

## Claims

- Timing (pass #1): **measured**.
- Sound / repitch (pass #2): **measured** (see `metrics.json` merged by plots script).
- Musicality of factory MIDI banks: **inferred** from pattern rules in `MidiPatternLibrary.cpp`; not human A/B judged.
- DAW manual testing: **not performed** (offline harness only).