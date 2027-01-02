# WAVE-909 Elite Continuous-Improvement Pass #2

Stacked on PR #183 (`cursor/wave909-elite-sound-quality-fe47`).

## Target weakness

Polyphonic / voice-steal **onset clicks** (~−1 dBFS sample deltas on trap 808 chord tests) and **filter-envelope zipper** from unsmoothed ZDF coefficient updates.

## Fix (single coherent pass)

1. **3 ms per-voice onset ramp** on every note-on (limits simultaneous 16-voice chord glitches).
2. **Voice steal:** pick quietest envelope level; **8 ms** crossfade from last mono output when reusing a voice.
3. **Filter:** ~120 Hz one-pole smoothing on normalized cutoff; `resetWithCutoff()` seeds state on note-on.

## Measured [executed]

| Probe | Before | After |
|-------|--------|-------|
| `poly17` simultaneous click (10 ms) | −1.01 dBFS | −6.79 dBFS |
| `voice_steal_poly17` (`poly17hold` render) click | −1.01 dBFS | −8.22 dBFS |
| `pluck_click` onset click | −29.12 dBFS | −30.95 dBFS |
| CPU (`Wave909CpuBench`, 16 voices, p6) | 15.93% | 16.27% |

See `metrics.json`, `spectrum_before/`, `spectrum_after/`, `wav_before/`, `wav_after/`.

## Verification [executed]

- `ctest -R Wave909`
- `bash Wave909/tests/golden/verify_golden.sh` (goldens refreshed for onset ramp)
- `pluginval` strictness 5 on Linux `WAVE-909.vst3`