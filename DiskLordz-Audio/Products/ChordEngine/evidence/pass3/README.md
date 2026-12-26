# CHORD ENGINE — elite continuous-improvement pass #3

Stacked on PR #204 (`cursor/chord-engine-release-declick-3d84`).

## Weakest remaining area (measured)

After pass #1 (PolyBLEP + envelopes) and pass #2 (smooth attack/release + ceiling), audition **genre timbre** was still too bright for dark trap / phonk: HF energy sat only ~−14 dB below total on the trap-chord render, with no sub weight.

## Fix

- −1 octave sine sub-oscillator per voice
- **Attack-gated mix:** identical 65/65 saw+sine during the 4 ms smoothstep attack (preserves pass #2 note-on click metric)
- After attack: **52/28/20** saw / sine / sub for darker sustain

## Reproduce

```bash
chmod +x Products/ChordEngine/evidence/pass3/run_measurements.sh
./Products/ChordEngine/evidence/pass3/run_measurements.sh
```

Outputs: `metrics.json`, `plots/`, `wavs/before|after/` (demo peaks capped at −0.5 dBFS by the harness).