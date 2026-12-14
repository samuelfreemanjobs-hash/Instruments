# SynthForge elite underground pass (trap / phonk / hip-hop)

## Weakest area (before)

- No committed factory bank (`0` presets).
- Trap prompt routing: `1/6` useful categories; 808/pad/cowbell/pluck misrouted.
- Preview synth used fixed `220 Hz` fundamental (808 and cowbell measured incorrectly).

## After (this PR)

- `116` presets in `synth_forge/data/factory/underground_bank.json` (10 slot types × Minilogue XD + ZEN-Core).
- Structural audit: quotas met, `0` duplicate fingerprints, `0` parameter range violations.
- Spectral preview gates: `10/10` categories pass (see `after_metrics.json`).
- Prompt routing improved: `5/6` vs legacy baselines (`after_metrics.json` → `prompt_routing`).
- Category-aware preview f0 (e.g. 808 → `55 Hz`, cowbell → `880 Hz`).
- Demo WAVs under `wavs/` (peak ≤ −0.5 dBFS).

## Commands

```bash
cd tools/synth-forge
python3 scripts/measure_underground_bank.py --json-out evidence/elite-underground-pass/after_metrics.json
python3 scripts/render_underground_evidence.py --out-dir evidence/elite-underground-pass/wavs
pytest tests/test_underground_bank.py -v
```