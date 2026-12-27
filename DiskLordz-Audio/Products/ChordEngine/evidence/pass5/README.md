# CHORD ENGINE — elite continuous-improvement pass #5

Stacked on PR #225 (`cursor/chord-engine-elite-pass4-legato-d6ca`).

## Weakest remaining area (measured)

Passes #1–#4 hardened preview timbre, envelopes, and legato progression switching. The **starter progression bank** still voiced every step with wide octave-stacked spread, pushing upper voices to **MIDI 96** — far above dark trap / phonk / Memphis low-mid audition range.

## Fix

- `buildVoicedChord` — close-position spread (semitone widen, not +12-per-voice stack); trap top ceiling scales with spread
- `buildProgressionVoicing` — octave-shift voice-leading vs previous step; trap register guard + de-muddy low clusters
- `PluginProcessor::notesForStep` — uses progression voicing with `heldNotes_` reference

## Reproduce

```bash
chmod +x Products/ChordEngine/evidence/pass5/run_measurements.sh
./Products/ChordEngine/evidence/pass5/run_measurements.sh
```

Outputs: `metrics.json`, `plots/`, `wavs/before|after/` (preview synth exports capped at −0.5 dBFS).