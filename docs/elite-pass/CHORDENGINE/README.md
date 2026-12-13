# CHORD ENGINE — elite sound-quality pass (preview synth)

Commercial trap/phonk/drill producers need the **built-in audition path** to stay clean under bright chord voicings. This pass measured the `PreviewSynth` offline, fixed the weakest area, and checked results back into `metrics.json`.

## Diagnosis (measure first)

| Candidate | Result |
|-----------|--------|
| Oscillator aliasing (MIDI 84 / 72) | **Weakest sustained defect** on `main`: alias spur ≈ −64.7 dBFS |
| Note-on clicks | **Severe** on `main` with HP click metric ≈ −21 dBFS |
| Note-off clicks | HP metric ≈ −20.5 dBFS before/after (dominated by tonal HF, not a digital pop) |
| Filter / chorus / stereo | N/A — processor has mono preview sum only |
| Strum / voice steal | Not exercised in harness (sequencer MIDI unchanged) |
| CPU 8-voice chord | ≈0.40% of realtime @ 48 kHz / 512 |

**Fix:** PolyBLEP band-limited saw + sample-rate–aware 4 ms attack / 85 ms release; `noteOn` ramps from zero.

## Reproduce

```bash
./docs/elite-pass/CHORDENGINE/run_measurements.sh
```

Build target: `ChordEngine_PreviewSynthMetrics` (enabled with `DISKLOORDZ_AUDIO_BUILD_TESTS=ON`).

## Artifacts

| Path | Description |
|------|-------------|
| `metrics.json` | Before/after numbers + deltas |
| `plots/spectrum_midi84_*.png` | Offline FFT of MIDI 84 demo tone |
| `wavs/before/*` / `wavs/after/*` | ≤10 s demo renders; trap chord normalized to ≤−0.5 dBFS peak |

## Listening note

Numbers are **offline** on the preview synth, not a DAW session. Host MIDI output and UI are unchanged.