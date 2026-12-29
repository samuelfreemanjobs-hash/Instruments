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
| Trigger attack click (2nd-diff peak, vs **PR #181** linear voice) | −14.0 dBFS | −15.9 dBFS | measured |
| Repitch foldback spur @ 7 kHz vs **14 kHz** fund (2×, HF probe) | −6.4 dBFS rel | −20.1 dBFS rel | measured |
| Master-gain zipper HF (2nd-deriv peak) | −12.2 dBFS | −30.3 dBFS | measured (attack smoothing on hot voices) |
| Factory MIDI seeds per track (max) | 12 | 14 | measured (curated phonk/trap) |
| CPU (median µs / 512 @ 48 kHz) | 2–3 | 2 | measured |

**Weakest area fixed:** voice trigger discontinuity and **post-decimation** anti-alias (alias folded before filtering).

**Fix:** **191-tap Kaiser-windowed sinc FIR** in the source domain **before** Catmull–Rom repitch when `phaseIncrement > 1.02`, plus ~2 ms / ~0.75 ms attack & release ramps. `before-pass2` metrics come from **`cursor/huckaby-elite-pass-sound-0e6c` (PR #181) linear voice** via `scripts/huckaby_elite_pass_capture_pr181_before.sh`.

**Alias harness:** 7 kHz + 20.5 kHz partial @ 96 kHz file → **14 kHz fund** and **7 kHz foldback** at 2× repitch; spur measured at the foldback bin.

## Reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby before-pass2
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby post-pass2
python3 scripts/huckaby_elite_pass_plots.py
```

Artifacts: `metrics.json`, `metrics_compare.png`, spectrum PNGs, `demo_trap_hat_roll_{before,after}.wav` (≤10 s, peak ≤ −0.5 dBFS).

## Pass #3 (stacked on Pass #2 / PR #217)

| Metric | Before (PR #217 hard steal) | After (fade-out + oldest voice) |
|--------|-----------------------------|----------------------------------|
| Voice steal level step (DC retrigger, dBFS) | **−4.4** | **−37.1** (~**33 dB** smoother) |
| Repitch alias (rel dBFS) | −20.1 | −20.1 (unchanged) |
| CPU median µs/block @ 48 kHz | 3 | 2 |

**Weakest area fixed:** polyphony voice steal discontinuity (always stealing slot 0 with hard retrigger).

**Fix:** defer retrigger until a ~3 ms sinusoidal fade-out completes on the stolen voice; when the pool is full, steal the **oldest** voice by generation counter (not fixed index 0).

`before-pass3` metrics come from **`cursor/huckaby-elite-pass-2-sound-86aa` (PR #217)** via:

`bash scripts/huckaby_elite_pass_capture_pass2_before.sh docs/elite-pass/Huckaby`

## Claims

- Timing (pass #1): **measured**.
- Sound / repitch (pass #2): **measured** (see `metrics.json` merged by plots script).
- Voice steal (pass #3): **measured** (continuous DC steal harness; not DAW poly stress).
- Musicality of factory MIDI banks: **inferred** from pattern rules in `MidiPatternLibrary.cpp`; not human A/B judged.
- DAW manual testing: **not performed** (offline harness only).

## Pass #4 (stacked on Pass #3 / PR #235)

| Metric | Before (PR #235 head) | After (FIR priming + presets) |
|--------|------------------------|-------------------------------|
| Hat-roll onset alias (2× hats, rel dBFS) | −52.1 | **−64.6** (~**12 dB** cleaner) |
| Trigger attack click (2nd-diff peak) | −15.9 | −16.2 |
| Steady-state repitch alias (rel dBFS) | −20.1 | −20.2 |
| Factory MIDI seeds per track (max) | 14 | **16** |
| CPU median µs/block @ 48 kHz | 2–3 | 3 |

**Weakest area fixed:** repitch FIR **boundary / priming** on fast hat-roll voice restarts (folded spur during the first bar of 16ths).

**Fix:** prime Kaiser FIR history on voice start; clamp filtered history at sample 0; linear filtered reads during attack; smootherstep 4.5 ms envelopes; lower anti-alias threshold **1.008**; four extra curated phonk/trap/underground factory patterns per core track.

`before-pass4` metrics: `bash scripts/huckaby_elite_pass_capture_pass3_before.sh docs/elite-pass/Huckaby`

```bash
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby before-pass4
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby post-pass4
python3 scripts/huckaby_elite_pass_plots.py
```