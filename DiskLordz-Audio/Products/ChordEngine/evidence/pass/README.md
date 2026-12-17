# CHORD ENGINE — elite pass #2 (rev 2: envelopes, not 1/N gain)

## What changed after review

PR #204 originally scaled gain by `1/N` voices, dropping 8-note peaks **~18 dB** without fixing a real clip risk (parent branch peak **−8.37 dBFS**). That scaling was **removed**.

**Kept:** smoothstep 4 ms attack, 5 ms eased exponential release, bus soft ceiling (tanh knee above ~−3 dBFS).

## Raw peak table (0.8 s, velocity 0.9 — same window)

| Voices | Before (pass #1 branch) | After (this PR) |
|--------|-------------------------|-----------------|
| 1 | −21.39 dBFS | −21.39 dBFS |
| 4 | −10.13 dBFS | −10.13 dBFS |
| 8 | −8.37 dBFS | −8.37 dBFS |

Note-on HP click (MIDI 60): **−45.68 → −42.04 dBFS** (same metric as `metrics.json`).

## Reproduce

```bash
./Products/ChordEngine/evidence/pass/run_measurements.sh
```

Plots use **metrics.json** and **un-normalized** `raw_*voice.wav` files (demo WAVs only attenuate if above −0.5 dBFS).