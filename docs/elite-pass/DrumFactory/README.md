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

## Tuning pass (PR stacked on #177)

808 settled fundamental (0.32–0.48 s window, parabolic autocorrelation) is enforced in `MemphisPhonkEngineContracts` (±0.5 Hz vs `endFreq` across export tuning variants).

| Kick f0 @ 44 Hz target | Before (legacy 0.08–0.28 s window) | After (settled window + engine) |
|------------------------|-------------------------------------|----------------------------------|
| Error (Hz) | 6.85 | **0.33** |

Evidence: `metrics_tuning.json`, `spectrum_kick_fundamental_tuning.png`, `wav_tuning_before/` / `wav_tuning_after/`.

Engine changes: analytic phase for exponential pitch sweep, click fade-in gate, pre-tanh lowpass on kick cassette chain.

## Hat alias pass (PR stacked on #197 — elite CI #3)

| Closed hat 15–22 kHz band (rel dB) | Before | After |
|------------------------------------|--------|-------|
| Alias / HF leak | **−13.94** | **−49.13** |
| Max sample step (first 256) | **1.076** | **0.640** |

Evidence: `metrics_pass3.json`, `spectrum_hat_pass3_before_after.png`, `waveform_hat_onset_pass3.png`, `wav_pass3_before/` / `wav_pass3_after/`.

Engine: band-limited hat partials, split metal/noise filter paths, smoothed cassette hiss, hat-specific Occult Tape chain.

## Snare alias / transient pass (PR stacked on #208 — elite CI #4)

| Snare gate (48 kHz offline) | Before | After |
|-----------------------------|--------|-------|
| 15–22 kHz alias (rel dB) | **−42.49** | **−58.17** |
| Max sample step (first 256) | **0.686** | **0.526** |
| CPU % / 2-bar loop | 0.629 | 0.677 |

Evidence: `metrics_pass4.json`, `spectrum_snare_pass4_before_after.png` (incl. delta panel), `waveform_snare_onset_pass4.png`, `wav_pass4_before/` / `wav_pass4_after/`.

Engine: band-limited snare body, split wire bus, pre-tanh LPF on cassette, smoothed onset ramps.

## Closed-hat transient + HF pass (PR stacked on #227 — elite CI #5)

| Closed hat gate (48 kHz offline) | Before (PR #227) | After |
|----------------------------------|------------------|-------|
| 15–22 kHz alias (rel dB) | **−49.11** | **−60.97** |
| Max sample step (first 256) | **0.640** | **0.528** |
| CPU % / 2-bar loop | 0.637 | 0.658 |

Evidence: `metrics_pass5.json`, `spectrum_hat_pass5_before_after.png` (incl. delta panel), `waveform_hat_onset_pass5.png`, `wav_pass5_before/` / `wav_pass5_after/`.

Engine: pre/post-FX onset ramps on hat bus, softer metal tanh blend, pre-tanh 7.2 kHz cassette guard, export slew cap.

## Open-hat transient + decay pass (PR stacked on #236 — elite CI #6)

| Open hat gate (48 kHz offline) | Before (pass #5 head) | After |
|--------------------------------|------------------------|-------|
| 15–22 kHz alias (rel dB) | **−60.70** | **−75.62** |
| Max sample step (first 256) | **0.552** | **0.477** |
| Tail energy (last 128, dBFS) | **−38.25** | **−44.51** |
| CPU % / 2-bar loop | 0.645 | 0.652 |

Evidence: `metrics_pass6.json`, `spectrum_open_hat_pass6_before_after.png`, `waveform_open_hat_onset_pass6.png`, `wav_pass6_before/` / `wav_pass6_after/`.

Engine: open-hat-only slower onset, pre-tape soft bus, longer cassette ramps, 42 ms tail fade, export slew guard.

## Snare 2× saturation + onset pass (PR stacked on #248 — elite CI #8)

| Snare gate (multi-rate offline) | 44.1 kHz | 48 kHz | 96 kHz |
|---------------------------------|----------|--------|--------|
| 15–22 kHz alias (rel dB) before | **−58.9** | **−58.2** | **−46.2** |
| 15–22 kHz alias (rel dB) after | **−65.8** | **−66.8** | **−63.8** |
| Δ HF (dB, more negative) | **+6.9** | **+8.6** | **+17.6** |
| Max sample step (first 256) before | **0.608** | **0.526** | **0.166** |
| Max sample step (first 256) after | **0.437** | **0.370** | **0.061** |

CPU % / 2-bar loop: 48 kHz **0.653 → 0.692**; 96 kHz **0.677 → 1.356** (snare-only 2× cassette path).

Evidence: `metrics_pass8.json`, `spectrum_snare_pass8_before_after.png`, `waveform_snare_onset_pass8.png`, `wav_pass8_before/` / `wav_pass8_after/`.

Engine: split body/wire onsets, longer ramps, pre-tape bus softening, 2× oversampled snare cassette chain, export slew cap 0.52.

## Not claimed here

- Not DAW-tested (offline export engine + ctest only)