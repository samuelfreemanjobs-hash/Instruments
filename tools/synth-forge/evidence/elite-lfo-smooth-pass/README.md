# SynthForge elite pass #3 — LFO filter modulation + cutoff smoothing

## Weakest measurable area

Preview presets expose **`lfo_rate`** and **`lfo_depth`** (SynthForge UI, XD CC map, underground bank), but `synthesize_preview` **never applied LFO**. After pass #2 added a static resonant lowpass, the next gap was **time-varying filter cutoff without smoothing**: modulating a biquad per sample without a control ramp produces **zipper / sideband junk** in the 2.5–14 kHz band, and fast attacks still showed **note-on clicks** on reese/pluck categories.

This pass:

1. Applies LFO sine modulation to normalized **filter cutoff** in the preview renderer.
2. Runs a **time-varying RBJ lowpass** with an **~8 ms one-pole smoother** on cutoff Hz (removes zipper under LFO).
3. Adds a **3.5 ms cosine onset ramp** after the ADSR (de-clicks fast-attack phonk sources).

Hardware export paths are unchanged; gates still use `render_samples()` → `synthesize_preview()`.

## Before / after (same probe patch)

Probe: `phonk_reese`, `lfo_rate=0.62`, `lfo_depth=0.88`, resonant filter — **unsmoothed** vs **smoothed** on the same branch.

| Metric | Before (no LFO / static filter† OR unsmoothed LFO‡) | After |
|--------|------------------------------------------------------|-------|
| LFO affects preview spectrum | no† | yes (`centroid_delta` > 40 Hz in tests) |
| Max filter block cutoff jump (Hz) | **283** ‡ | **181** |
| Zipper sideband energy (2.5–14 kHz) | ‡ higher | measured in `after_metrics.json` |
| CPU (typical cowbell preset, 1.2 s) | **~35 ms** | **~48 ms** |
| Bank spectral gates | 10/10 | **10/10** |

† Pre-pass #3: LFO ignored entirely. ‡ Apples-to-apples on this branch: `smooth_filter=False` vs `True` with LFO enabled.

## Artifacts

- `before_metrics.json` / `after_metrics.json`
- `plots/` — spectrum + onset waveform
- `wavs/demo_*_lfo.wav` — peaks ≤ −0.5 dBFS

## Commands

```bash
cd tools/synth-forge
pytest tests -v
python3 scripts/measure_lfo_smooth_pass.py \
  --phase baseline_before_lfo_smooth \
  --json-out evidence/elite-lfo-smooth-pass/before_metrics.json
python3 scripts/measure_lfo_smooth_pass.py \
  --json-out evidence/elite-lfo-smooth-pass/after_metrics.json \
  --plots-dir evidence/elite-lfo-smooth-pass/plots \
  --wav-dir evidence/elite-lfo-smooth-pass/wavs
```

## CI

- `.github/workflows/synth-forge.yml` — pytest + underground bank measure + LFO smooth measure
- `.github/workflows/xd-patch-architect.yml` — Windows x64 VST3 **pluginval strictness 5** + artifact (companion plugin; runs when preview DSP changes)