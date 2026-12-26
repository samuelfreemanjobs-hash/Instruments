# Drum Factory — elite sound pass (MemphisPhonkFactory)

DiskLordz **Drum Factory Phase 1** ships procedural one-shots through the JUCE export engine in `vst/MemphisPhonkFactory`. This folder holds **offline, measured** evidence for commercial trap/phonk/drill readiness (not GUI polish).

## Weakest area fixed (measured)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Kick tail energy (128-sample window, dBFS) | −17.11 | −32.68 | **+15.57 dB** |
| Kick peak (dBFS) | −1.01 | −0.54 | meets −0.5 ceiling |
| Kick DC offset | 0.00192 | ~0 | removed |

**Cause (measured):** 808 kicks were exported at fixed duration while envelope + cassette chain still carried ~−16 dBFS at the buffer end — a hard chop in MPC/DAW samplers.

**Fix:** `finalizeOneShot()` on all MPC one-shot generators — DC removal, 20 ms cosine fade to zero, peak normalize to **−0.5 dBFS**.

## Run measurements locally

```bash
cd vst/MemphisPhonkFactory
# JUCE 8.0.15 at ../JUCE (CI clones if missing)
CC=gcc-12 CXX=g++-12 cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target MemphisPhonkEliteMeasure MemphisPhonkEngineTests
ctest --test-dir build -R MemphisPhonk --output-on-failure
./build/MemphisPhonkEliteMeasure_artefacts/Release/MemphisPhonkEliteMeasure
```

Refresh plots + demo WAVs (after rebuilding):

```bash
bash docs/elite-pass/DrumFactory/run_elite_pass.sh
```

## Artifacts

- `metrics.json` — before/after table (CPU %, peaks, tails)
- `wav_before/` / `wav_after/` — ≤10 s demos, peaks ≤ −0.5 dBFS
- `spectrum_*_before_after.png` — normalized magnitude spectra

## Standards

- Peak ceiling **−0.5 dBFS** per DiskLordz autonomous coder / factory rules
- Python kit factory QA (`disklordz/lofi12-phonk-factory/scripts/drum_qa.py`) remains separate; this pass targets the **VST export engine** used in PR #134 kit lane.

## Not claimed here

- No in-DAW validation (offline only)
- 808 sub pitch error (~7 Hz) — not improved this pass; candidate for a follow-up elite pass