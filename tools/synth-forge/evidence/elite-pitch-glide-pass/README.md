# SynthForge elite pass #4 — pitch_glide / 808 portamento

## Weakest measurable area

Underground bank presets and timbre vectors expose **`pitch_glide`** (trap 808 slide, phonk reese drift). Passes #1–#3 never applied it in `synthesize_preview` — varying glide **0.02→0.55** left early centroid and f0 **unchanged** (legacy path).

## Before / after (probe: sub_808 @ 55 Hz)

| Metric | Before (glide ignored) | After (portamento) |
|--------|------------------------|---------------------|
| Centroid delta glide 0.02 vs 0.55 | **0 Hz** | **10.1 Hz** param span |
| Instantaneous f0 span @ glide 0.55 | **0 Hz** | **10.3 Hz** (66.8→56.5 Hz) |
| CPU 808 render | **242.5 ms** | **246.6 ms** (+1.6%) |
| Bank spectral gates | 10/10 | **10/10** |

## Artifacts

- `before_metrics.json` / `after_metrics.json`
- `plots/pitch_glide_spectrogram.png`, `plots/pitch_glide_f0_track.png`
- `wavs/demo_*_glide.wav` (peak ≤ −0.5 dBFS)

## Commands

```bash
cd tools/synth-forge
python3 -m pytest tests -v
python3 scripts/measure_pitch_glide_pass.py \
  --json-out evidence/elite-pitch-glide-pass/after_metrics.json \
  --plots-dir evidence/elite-pitch-glide-pass/plots \
  --wav-dir evidence/elite-pitch-glide-pass/wavs
```

## Glide onset (review rework)

**Removed:** 808 morph taper / crossfade (caused ~48 ms silence dip on bright glides).

**Kept:** Lookahead **pitch-following harmonic cap** (`maximum_filter1d` on `inst_hz`).

**Probes:** High-pitched glides only (`high_808_slide` f0=280 Hz, memphis/cowbell @ 880 Hz). Sub-55 Hz 808 alias not claimed.

**Baseline:** `render_with_legacy_percentile_bl` (pass #4 glide + 8th-percentile cap). **#221 row:** same params, `pitch_glide` off (flat pitch reference only).

See `onset_after_metrics.json` for 44.1 / 48 / 96 kHz fold + `splice_neighbor_rms_ratio_fixed` (~0.87–0.98, no dip).

Harness: `scripts/measure_glide_onset_pass.py`.

## CI / VST

- SynthForge: `.github/workflows/synth-forge.yml`
- XD Patch Architect (preview_dsp triggers): `.github/workflows/xd-patch-architect.yml` — Windows artifact `XD-Patch-Architect-vst3-windows`, pluginval strictness 5