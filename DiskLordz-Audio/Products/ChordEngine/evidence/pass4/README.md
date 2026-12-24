# CHORD ENGINE — elite continuous-improvement pass #4

Stacked on PR #216 (`cursor/chord-engine-elite-pass3-tone-5f9b`).

## Weakest remaining area (measured)

Passes #1–#3 hardened anti-aliasing, envelopes, and dark-trap timbre, but **progression audition** still did a full `noteOff` + `noteOn` on every bar step. That measurable hard-swap click dominated the offline progression-step test versus alias, HF balance, or preset count.

## Fix

- `PreviewSynth::retargetNotes` — legato chord retarget (release departed voices only; attack newcomers; hold shared MIDI notes)
- `PluginProcessor::startChord` — legato diff on preview synth; host MIDI diffs `hostMidiHeldNotes_` separately
- Host MIDI toggle ON catch-up + toggle OFF flush (independent of preview `heldNotes_`)
- `noteOn` — reuse active voice for the same MIDI note (no phase/amp reset)

## Reproduce

```bash
chmod +x Products/ChordEngine/evidence/pass4/run_measurements.sh
./Products/ChordEngine/evidence/pass4/run_measurements.sh
```

Outputs: `metrics.json`, `plots/`, `wavs/before|after/` (demo peaks capped at −0.5 dBFS by the harness).