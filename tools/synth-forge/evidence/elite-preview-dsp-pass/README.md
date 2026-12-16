# SynthForge elite pass — preview DSP (filter + band-limiting)

## Weakest measurable area

Offline **browser preview** (`synth_forge/audio_engine.py`) drives spectral CI gates and demo WAVs for the underground factory bank. After PR #190 fixed bank depth and category-aware pitch, the preview still:

- Ignored **`filter_cutoff`** (spectral centroid unchanged across cutoff 0.1–0.9).
- Ignored **`filter_resonance`** entirely.
- Used **non-band-limited** square mixing (`np.sign(sin)`), leaving ~**−22 dB** non-harmonic alias energy on phonk cowbell.

Hardware export paths were unaffected; this pass upgrades the **measurable preview renderer** used in `bank_quality` and evidence scripts.

## Before / after

| Metric | Before | After |
|--------|--------|-------|
| Cutoff centroid delta (phonk cowbell) | **0 Hz** | **3945 Hz** |
| Alias energy (phonk cowbell) | **−21.97 dB** | **−60.77 dB** |
| `filter_resonance` active | no | yes (RBJ lowpass, Q clamped) |
| CPU (1.2 s cowbell render) | **1.64 ms** | **35.0 ms** |
| Bank spectral gates (10 categories) | 10/10 | **10/10** |

CPU rose because preview now runs additive band-limiting + biquad filtering per render; still &lt;40 ms on CI Ubuntu runners for a 1.2 s clip.

## Artifacts

- `before_metrics.json` / `after_metrics.json`
- `plots/` — labelled spectrum comparisons
- `wavs/demo_*_dsp.wav` — peaks ≤ −0.5 dBFS

## Commands

```bash
cd tools/synth-forge
pytest tests -v
python3 scripts/measure_preview_dsp.py \
  --json-out evidence/elite-preview-dsp-pass/after_metrics.json \
  --plots-dir evidence/elite-preview-dsp-pass/plots \
  --wav-dir evidence/elite-preview-dsp-pass/wavs
python3 scripts/measure_underground_bank.py --json-out evidence/elite-underground-pass/ci_metrics.json
```

## CI note

SynthForge is a **Python preset workstation**, not a JUCE VST3. CI: `.github/workflows/synth-forge.yml` (pytest + underground bank measure + hardware-preset-designer self-test). No Windows pluginval artifact applies to this product.