# Elite pass 2026-12-19 — VCF zipper + legato envelopes (pass #4)

## Audit (post–#206)

| Area | Status after prior passes |
|------|---------------------------|
| Saw/PWM C7 aliasing | ≥105 dB margin (unchanged) |
| Voice steal / legato ladder retrigger | Fixed (#191 / #206) |
| Chorus LFO corners | ~−27 dB click metric — minor vs zipper |
| **Host-modulated VCF cutoff** | **Weakest:** HF STFT flux **~14.3 dB** rel @ 9 Hz cutoff wiggle with **8 ms** smoothers (zipper/hash) |

Trap/phonk/underground patches lean on fast filter moves (Wah smoke, phonk leads, noise+HPF stacks). Parameter smoothing at 10 ms was the remaining measurable zipper source.

## Fix

1. **VCF cutoff/res smoother time 8 ms → 28 ms** (production default; `measurementLegacyFastVcfSmooth` for A/B).
2. **Same-note legato amp + filter envelopes** (`noteOnLegato`) so held 16th-note leads do not re-punch ADSR (stacked on #206 ladder preservation).

## Before / after (offline harness)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| HF STFT flux (>5.5 kHz) @ 9 Hz cutoff mod | **14.30 dB** rel | **11.99 dB** rel | **+2.30 dB** less zipper |
| CPU (6-voice chord torture, see `cpu-benchmark.txt`) | ~9.80% | ~9.80% | within noise |

Harness: `JunovaEliteProof` + `plot_vcf_zipper.py`. Demo WAVs peak-normalized to **−0.5 dBFS** (`vcf-zipper-before.wav` / `vcf-zipper-after.wav`).

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261219
python3 Junova-X/tools/plot_vcf_zipper.py Junova-X/docs/elite-pass/pass-20261219
```

Plots: `vcf-zipper-spectrogram.png`. Metrics: `vcf-zipper-metrics.json`.

## Checks run (no DAW)

- `ctest -R JunovaX` (arpeggiator + synth engine)
- `pluginval` strictness **5** on `Junova-X.vst3`
- `bash tests/golden/verify_junova_golden.sh` (goldens refreshed for smoother VCF)