# WAVE-909 Elite Continuous-Improvement Pass #4

Stacked on PR #229 (`cursor/wave909-elite-pass3-hf-aa-2567`).

## Target weakness (measured on parent)

After pass #3, **filter-cutoff / drive / wavetable automation** was the weakest measurable area for host-style real-time control: `SmoothedValue::skip(numSamples)` advanced smoothers once per buffer, so each 512-sample block used a single parameter value (zipper steps when cutoff moves on split blocks).

Gate probe: `Wave909ParamZipperBench` — 512-sample blocks, Haunted Keys preset, sustained note, cutoff jumps at **samples 64 and 300**; metric = max sample-to-sample step (dBFS) in the automation window.

| Sample rate | Before (parent) | After (pass #4) | Δ (quieter = negative) |
|-------------|-----------------|-----------------|-------------------------|
| 44.1 kHz | −26.44 dBFS | **−32.36 dBFS** | **−5.92 dB** |
| 48 kHz | −24.48 dBFS | **−30.67 dBFS** | **−6.19 dB** |
| 96 kHz | −37.04 dBFS | −37.56 dBFS | −0.52 dB |

Legacy scalar probes at 48 kHz (subzero / darkbell / alias suite) stay within ~0.5 dB spectral parity; see `metrics.json` `by_sample_rate.48000`.

## Fix

- `Wave909AudioProcessor::processBlock` — per-sample `getNextValue()` on cutoff, wavetable position, and drive; sample-accurate MIDI; same 20–25 ms smoothing time constants.
- `Wave909ParamZipperBench` — reproducible split-block automation measurement target.
- `measure_wave909.py --pass4` — 44.1 / 48 / 96 kHz tables + zipper metric.

## CPU

`Wave909CpuBench` (16 voices, program 6, 48 kHz / 512): **16.33% → 16.62%** of one core (same run, exercises per-sample path).

## Caveats

- Per-sample engine stepping can shift offline render phase vs block-wise engine calls; **golden WAVs under `Wave909/tests/golden/` were re-rendered** (not user master assets).
- Zipper gain at 96 kHz is modest; dominant wins are 44.1 / 48 kHz (typical trap DAW session rates).

## Verification

```bash
cmake --build build --target Wave909_VST3 Wave909OfflineRender Wave909ParamZipperBench Wave909CpuBench Wave909Tests
ctest -R Wave909
bash Wave909/tests/golden/verify_golden.sh
python3 docs/elite-pass/WAVE-909/measure_wave909.py before --pass4
python3 docs/elite-pass/WAVE-909/measure_wave909.py after --pass4
xvfb-run -a python3 scripts/vst/run_pluginval.py --discover build/Wave909/Wave909_artefacts/Release/VST3 --strictness-level 5
```