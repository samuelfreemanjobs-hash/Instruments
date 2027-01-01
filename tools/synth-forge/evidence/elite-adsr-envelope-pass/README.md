# SynthForge elite pass #4 — ADSR continuity + host filter state

Stacked on PR #221 (`cursor/synthforge-preview-lfo-smooth-640f`).

## Weakest measurable area (base branch)

1. **Envelope**: hard attack→decay join (`decay` started at 1.0 while attack ended ~0.83) → up to **0.17** level step on trap pluck parameters.
2. **Host blocks**: resetting DF2T filter state every 512 samples while cutoff automation continues → large output mismatch vs continuous filter.

## Fix

- ADSR segments start/end at actual junction levels; short buffers rescale segment lengths; sustain bridge from decay tail.
- `synthesize_preview_host_blocks(..., reset_filter_each_block=False)` keeps biquad delays across 512-sample blocks (CC jumps at samples 64 & 300).

## Commands

```bash
cd tools/synth-forge
python3 -m pytest tests -v
python3 scripts/measure_adsr_envelope_pass.py \
  --json-out evidence/elite-adsr-envelope-pass/after_metrics.json \
  --plots-dir evidence/elite-adsr-envelope-pass/plots \
  --wav-dir evidence/elite-adsr-envelope-pass/wavs
```

## CI

- `.github/workflows/synth-forge.yml`
- `.github/workflows/xd-patch-architect.yml` — Windows VST3 + pluginval strictness 5