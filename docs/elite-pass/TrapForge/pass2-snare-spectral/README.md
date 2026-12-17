# TrapForge elite pass 2 — snare spectral shaping (send-back)

Stacked on PR #185 (`cursor/trapforge-elite-sound-pass-29dd`). Branch: `cursor/trapforge-snare-spectral-pass-c920`.

## Baseline (legacy flat noise, same 0–80 ms window @ −0.5 dBFS peak)

| Band / metric | Before | After | Δ |
|---------------|--------|-------|---|
| Body ~200 Hz RMS (`snare_band_body_200hz_dbfs`) | −38.0 | −16.2 | **+21.8 dB** |
| Wire 1.5–4 kHz RMS (`snare_band_wire_1p5_4k_dbfs`) | −25.7 | −27.4 | −1.7 dB (narrower resonance; see prominence) |
| Hiss >8 kHz RMS (`snare_band_hiss_above_8k_dbfs`) | −20.3 | −42.3 | **−22.0 dB** |
| Wire peak prominence 1.5–4 kHz vs 450–950 Hz mean (`snare_wire_peak_prominence_1p5_4k_db`) | +8.2 | +20.7 | **+12.6 dB** (visible ~2 kHz bump) |
| `snare_alias_above_4k_norm_db` | −0.80 | −22.6 | −21.8 dB |
| `snare_onset_max_jump_normalized` | 1.97 | 0.56 | −1.41 |
| Demo WAV peak (ffmpeg `volumedetect`) | −0.5 dB | −0.5 dB | capped |

## CPU @ 48 kHz / 512 (offline proxy)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| `estimated_cpu_pct_48k_512_one_voice` (factory set) | 32.10% | 32.10% | **−0.01 pt** (no +3 pt regression) |
| `snare_only_cpu_pct_48k_512` | 6.53% | 13.67% | **+7.14 pt** (snare DSP heavier; factory mix unchanged) |

## Fix (SOUTHSIDE_SNARE)

- Tunable wire band-pass (~2.0–2.45 kHz from `tx.noise`), single biquad Q≈3.1
- Snap + wire tail layers on filtered noise; fast-decay HF “air” (7.2 kHz HP)
- Pitched membrane body; **no** unfiltered flam clap stack
- Legacy baseline: `renderSnareLegacyFlatNoise` (flat noise) for before renders
- Evidence: `demo_snare_before.wav` included; spectrum PNG uses fixed dBFS axes (not per-trace max norm)

Kick / 808 paths unchanged.

## Reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target TrapForgeEliteMeasure TrapForgeTests TrapForge_VST3
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out docs/elite-pass/TrapForge/pass2-snare-spectral --before > docs/elite-pass/TrapForge/pass2-snare-spectral/before_measure.json
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out docs/elite-pass/TrapForge/pass2-snare-spectral --after > docs/elite-pass/TrapForge/pass2-snare-spectral/after_measure.json
python3 disklordz/trap-forge/tools/plot_pass2_snare.py
ctest --test-dir build -R TrapForge --output-on-failure
python3 scripts/vst/run_pluginval.py --discover build/disklordz/trap-forge/plugin/TrapForge_artefacts/Release/VST3 --strictness 5
```