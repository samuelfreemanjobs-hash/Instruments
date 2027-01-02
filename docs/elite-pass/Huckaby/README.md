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

## Pass #5 (stacked on Pass #4 / PR #251)

| Metric | Before (PR #251) | After |
|--------|------------------|-------|
| Gain zipper HF @ 44.1 kHz host (2nd-deriv peak dBFS) | −33.5 | **−36.0** (~2.5 dB quieter) |
| Gain zipper HF @ 48 kHz host | −30.3 | **−32.9** (~2.7 dB) |
| Gain zipper HF @ 96 kHz host | −43.4 | **−47.6** (~4.2 dB) |
| Repitch alias (rel dBFS @ 48 kHz, 2× harness) | −20.1 | −20.1 (unchanged) |
| Hat-roll alias @ 48 kHz | −10.3 | −10.3 (unchanged) |
| Onset vs PR #235 goldens (max abs) | 0 | 0 |
| CPU median µs/block @ 48 kHz | 3 | 2–3 |

**Weakest area fixed:** master-gain automation zipper when the sequencer slices each DAW buffer (longer linear smoothing + apply gain on each internal 16th-tick sub-block).

**Voice tweak:** `filteredAt(-1)` now returns `0` so Catmull reads do not pull stale ring state at FIR cold start (onset goldens still pass).

```bash
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby before-pass5
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby post-pass5
python3 scripts/huckaby_elite_pass_plots.py
```

## Pass #4 (stacked on Pass #3 / PR #235) — presets + regression guard

PR #251 originally shipped broken voice changes (FIR ring priming, 4.5 ms attack, invalid rectified hat-roll FFT). Those are **reverted**; playback matches PR **#235** again. This pass keeps **four extra curated phonk/trap/underground factory MIDIs per core track** and adds **onset fidelity** tests (first 5 ms vs PR #235 goldens at mismatched rates).

| Metric | PR #235 (`before-pass4`) | PR #251 (fixed head) |
|--------|--------------------------|----------------------|
| Onset max abs error vs PR #235 goldens (6 host/file pairs) | 0 | 0 |
| Attack peak @ 1 ms (48 kHz file, host 44.1 / 48 / 96 kHz) | −67.5 / −0.72 / −0.72 dBFS | unchanged (matches #235; broken pass #4 was ~15 dB quieter at 1 ms on 48 kHz host) |
| Steady-state repitch alias (rel dBFS, 96 k→48 k probe) | −20.1 | −20.1 |
| Hat-roll alias (same probe + pattern, rel dBFS) | −10.3 | −10.3 (no extra DSP fix; denser pattern vs single hit) |
| Trigger click (dBFS) | −15.9 | −15.9 |
| Voice steal click (dBFS) | −37.1 | −37.1 |
| CPU median µs/block @ 48 kHz | 3 | 5 |
| Factory MIDI seeds per track (max) | 14 | **16** |

`HuckabyPatternEngine_OnsetFidelity` compares the first **5 ms** of mismatched-rate hits to `Tests/golden/onset/onset_pr235_*.wav` (generated from PR #235 voice).

```bash
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure HuckabyPatternEngine_OnsetFidelity
./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure docs/elite-pass/Huckaby post-pass4
./build/HuckabyPatternEngine/HuckabyPatternEngine_OnsetFidelity
python3 scripts/huckaby_elite_pass_plots.py
```