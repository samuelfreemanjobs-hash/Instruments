# Elite pass 2026-12-16 — same-note legato retrigger clicks

## Weakest area

Prior passes fixed C7 saw/PWM aliasing (~105 dB margin) and poly voice steal (−26.5 dB slew). **Fast same-note legato retriggers** (trap lead / chord choke articulation) were still the weakest measured envelope/VCF metric: **+2.46 dB** worst sample slew vs body when the Moog ladder state was zeroed every retrigger.

## Fix

- Preserve **ladder filter state** on same-note retrigger (still reset on new notes / voice steal).
- Skip **analog drift reseed** on same-note retrigger (avoids needless pitch/discontinuity bursts).

## Before / after (offline harness)

| Metric | Before (ladder reset each retrigger) | After (this PR) | Δ |
|--------|--------------------------------------|-----------------|---|
| Worst slew vs body @ 80 ms retriggers | **+2.46 dB** | **−13.30 dB** | **+15.76 dB smoother** |
| CPU (8-note poly torture, 512 @ 44.1 kHz) | 9.82% (#159/#191 baseline) | **10.08%** | +0.26 pp (noise) |

Harness: `JunovaEliteProof` legato C4 note-on every 80 ms (held), VCF cutoff 0.5 / res 0.55, 2× filter OS. Demo WAVs peak-normalized to **−0.5 dBFS**.

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261216
python3 Junova-X/tools/plot_retrigger.py Junova-X/docs/elite-pass/pass-20261216 0.08
```

Plots: `retrigger-onset.png` (labelled axes, ms / dB). Metrics: `retrigger-metrics.json`.

## Checks run (no DAW)

- `ctest -R JunovaX` (arpeggiator + synth engine tests)
- `pluginval` strictness 5 on Linux-built `Junova-X.vst3`
- Full `JunovaEliteProof` scan (alias/steal regression guards unchanged)