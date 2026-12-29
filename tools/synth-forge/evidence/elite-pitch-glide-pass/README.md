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

## Glide onset anti-alias (PR #242 hold fix)

**Cause:** At note-on the portamento starts sharp (high `inst_hz`) while band-limiting used the **settled** pitch (8th-percentile over the full render). Rich square/saw harmonics during the first ~35 ms folded / burst in the HF band.

**Fix:** Lookahead instantaneous-pitch cap + short **808-only** morph taper into full brightness (glide span unchanged).

| Probe (35 ms window) | Before fold dB | After fold dB | Δ |
|----------------------|----------------|---------------|---|
| fast_808 @ 44.1 kHz | −35.43 | −36.53 | **−1.10 dB** |
| fast_808 @ 96 kHz | −34.91 | −36.00 | **−1.09 dB** |
| slow_808 @ 44.1 kHz | −36.51 | −36.35 | +0.16 dB |
| high_memphis @ 44.1 kHz | −13.29 | −13.29 | 0 |

Harness: `scripts/measure_glide_onset_pass.py` vs legacy percentile renderer and 4× reference.

CPU median (fast_808, 44.1 kHz): **131.7 ms → 134.6 ms** (+2.1%).

## CI / VST

- SynthForge: `.github/workflows/synth-forge.yml`
- XD Patch Architect (preview_dsp triggers): `.github/workflows/xd-patch-architect.yml` — Windows artifact `XD-Patch-Architect-vst3-windows`, pluginval strictness 5