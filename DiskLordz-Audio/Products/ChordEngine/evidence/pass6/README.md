# CHORD ENGINE — elite continuous-improvement pass #6

Stacked on PR #244 (`cursor/chord-engine-elite-pass5-voicing-a679`).

## Weakest remaining area (measured)

Audition could hold a chord for an entire bar while **root / scale / spread / inversion / preset** changed, but preview and host MIDI kept the **old voicing** until the next progression step. With inversion held at step 0, that mismatch was **7 semitones** vs the target voicing at **44.1, 48, and 96 kHz** (pass #5 register work did not address live parameter smoothing).

## Fix

- `computeVoicingFingerprint` + `syncVoicingFromParameters` — legato `startChord` on the active step when voicing parameters change mid-hold.

## Reproduce

```bash
chmod +x Products/ChordEngine/evidence/pass6/run_measurements.sh
./Products/ChordEngine/evidence/pass6/run_measurements.sh
```

Outputs: `metrics.json`, `plots/`, `wavs/` (demo WAV peaks capped at −0.5 dBFS).