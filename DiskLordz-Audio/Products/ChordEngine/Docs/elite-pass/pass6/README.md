# CHORD ENGINE — elite continuous-improvement pass #6

Stacked on PR #244 (`cursor/chord-engine-elite-pass5-voicing-a679`).

## Weakest remaining area (measured)

After passes #1–#5 (PolyBLEP, envelopes, timbre, legato voice diff, trap register voicing), the **legato progression-step HP click** stayed the loudest offline defect (~−15.1 dBFS at 48 kHz), above alias spurs (~−69/−75 dBFS) and CPU headroom.

## Fix

`PreviewSynth::retargetNotes` starts a **6 ms bus crossfade** from the ring-buffered mono sum when chord membership changes, so common-tone legato keeps pass #4 voice logic but avoids a hard spectral step on the summed bus.

## Reproduce

```bash
chmod +x Products/ChordEngine/Docs/elite-pass/pass6/run_measurements.sh
./Products/ChordEngine/Docs/elite-pass/pass6/run_measurements.sh
```

Outputs: `metrics.json`, `plots/`, `wavs/before|after/` (demo peaks capped at −0.5 dBFS @ 48 kHz).

## Listening note

The improvement is **~1–1.5 dB** on the harness click metric — honest and measurable, but subtle on very short trap stabs. Not a substitute for DAW mixing.