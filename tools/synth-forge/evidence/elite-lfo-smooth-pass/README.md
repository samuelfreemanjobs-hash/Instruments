# SynthForge elite pass #3 — LFO filter modulation + cutoff smoothing

## Weakest measurable area

Preview presets expose **`lfo_rate`** and **`lfo_depth`** (SynthForge UI, XD CC map, underground bank). Pass #3 applies LFO→filter cutoff and control smoothing. **Audit rework (PR #221):**

1. **Filter:** per-sample **DF2T RBJ lowpass** with continuous `z1/z2` state (no 256-sample coefficient swaps with stale `zi`).
2. **Onset metrics:** `onset_declick` applies only on the **after** render path in `measure_lfo_smooth_pass.py` (`onset_declick=False` for before baseline).

Hardware SysEx/binary export is unchanged (`synths/*` adapters do not call `synthesize_preview`).

## Before / after (probe: phonk reese, heavy LFO)

| Metric | Before path | After path |
|--------|-------------|------------|
| Cutoff control max step (Hz) | **257** (6-bit quantized) | **0.7** (8 ms smooth) |
| Onset click vs body (dB) | **−2.78** (no de-click ramp) | **−4.69** (with de-click) |
| Bank spectral gates | 10/10 | **10/10** |

See `after_metrics.json` for CPU and sideband probes.

## Artifacts

- `before_metrics.json` / `after_metrics.json`
- `plots/` — stacked spectrum (legend below plot) + split note-on waveforms
- `wavs/demo_*_lfo.wav`

## Commands

```bash
cd tools/synth-forge
python3 -m pytest tests -v
python3 scripts/measure_lfo_smooth_pass.py \
  --json-out evidence/elite-lfo-smooth-pass/after_metrics.json \
  --plots-dir evidence/elite-lfo-smooth-pass/plots \
  --wav-dir evidence/elite-lfo-smooth-pass/wavs
```

## CI

- `.github/workflows/synth-forge.yml`
- `.github/workflows/xd-patch-architect.yml` — Windows VST3 + pluginval strictness 5