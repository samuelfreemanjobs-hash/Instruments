# TrapForge elite pass 2 — snare spectral shaping

Stacked on PR #185 (`cursor/trapforge-elite-sound-pass-29dd`).

## Weakest measured area (before)

**Full-band white noise snare** — `snare_alias_above_4k_norm_db` ≈ **−0.39 dB** (≈83% of FFT energy above 4 kHz, expected for unfiltered noise). Factory preset `tx.noise` was ignored in `renderSnare`.

## Fix

Layered phonk/trap snare (ported from Memphis phonk recipe concepts):

- Pitched membrane body (`rootHz` + `pitchMod` / `pitchDecay`)
- RBJ band-pass “wires” ~2.05 kHz (Q 1.35) with short attack / decay
- Flam clap stack (3 offsets)
- `tx.noise` maps to snap/noise layer mix

Kick / 808 paths unchanged.

## Metrics summary (see `metrics.json`)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| `snare_alias_above_4k_norm_db` | −0.39 | −2.44 | **−2.06 dB** (less harsh broadband HF) |
| `snare_snap_2p5k_8k_vs_body_120_350_db` | +15.2 | −6.35 | body + snap layers (was HF‑noise only) |
| `snare_onset_max_jump_normalized` | 1.97 | 0.18 | **−1.79** (smoother attack) |
| CPU proxy @ 48 kHz / 512 | 29.7% | 32.7% | +3.0% |

Kick / 808 metrics unchanged (regression spot-check in harness output).

## Reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target TrapForgeEliteMeasure TrapForgeTests TrapForge_VST3
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out docs/elite-pass/TrapForge/pass2-snare-spectral
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out docs/elite-pass/TrapForge/pass2-snare-spectral --after
python3 disklordz/trap-forge/tools/plot_pass2_snare.py
ctest --test-dir build -R TrapForge --output-on-failure
```