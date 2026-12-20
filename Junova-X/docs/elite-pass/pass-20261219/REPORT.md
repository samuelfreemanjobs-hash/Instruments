# Elite pass 2026-12-19 — VCF zipper + legato envelopes (pass #4, rev 2)

## Blocker fixes (Sam review)

### 1. Legato / pluck retrigger

`noteOnLegato()` no longer skips ADSR stages on decay/sustain/release. It always re-enters **attack** from the current level (no level reset), fixing zero-sustain plucks and rapid same-note 16ths.

**Tests:** `ExpAdsrTests` (zero-sustain pluck, no sustain jump) + `SynthEngineTests` (held 16th peak regression).

### 2. VCF zipper without slow sweeps

Production VCF norm smoother restored to **8 ms**. Zipper reduction is **per-sample Moog ladder coefficient slew** (~1.6 ms), not 28 ms parameter damping.

Elite A/B harness:

| Arm | Param smooth | Ladder coeffs |
|-----|----------------|---------------|
| Before | snap each block (`measurementLegacyVcfParamSnap`) | snap |
| After (ship) | 8 ms | per-sample slew |
| Reference | **28 ms** smooth only (pass-4 regression) | ladder slew (same as ship) |

## Before / after (offline harness, 9 Hz cutoff mod)

| Metric | Before (snap) | After (8 ms + slew) | 28 ms ref | Δ (snap→ship) |
|--------|----------------|---------------------|-----------|----------------|
| HF STFT flux | ~39.8 dB | ~37.3 dB | — | **~2.5 dB** less zipper |
| HF crest centroid (4.2–11.5 kHz @ LFO top) | ~6.15 kHz | **~5.56 kHz** | **~4.91 kHz** | Ship **+650 Hz** vs 28 ms damping |

Demo WAVs: `vcf-zipper-{before,after}.wav` (peak ≤ −0.5 dBFS).

CPU (`cpu-benchmark.txt`): unchanged within noise vs pass-4 baseline (~9.8% one-core torture).

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof JunovaXSynthEngineTests
./build/Junova-X/JunovaXSynthEngineTests
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261219
python3 Junova-X/tools/plot_vcf_zipper.py Junova-X/docs/elite-pass/pass-20261219
```

## Checks (no DAW)

- `ctest -R JunovaX`
- `pluginval` strictness 5
- `bash tests/golden/verify_junova_golden.sh`