# Elite continuous-improvement pass #4

Stacked on PR `#220` (`cursor/trap-lord-elite-pass-3-1bec`). Offline headless renders only — no DAW claims.

## Weakest area (pre-pass audit on pass #3 parent)

`oscillator_aliasing` — `mean_alias_residual_db` **−18.52 dB** (goal **≤ −32 dB**). Dominated by high-note wavetable/supersaw leakage. **`phonk_dist_808`** (~−1 dB residual) drags the 3-probe mean because macro-dirt bitcrush is wideband by design; lead-only mean (`alias_supersaw` + `alias_wavetable`) tracks synthesis progress toward −32 dB.

## Fix (commercial band-limiting + harmonic-preserving phonk dirt)

- **Supersaw (engine 0):** 2× phase accumulation when `step > 0.034`.
- **Wavetable morph (engine 7+):** polyBLEP saw/pulse + `asin(sin)` triangle when audio-rate `step > 0.031` (`rateStep` guard so 2×/4× OS sub-steps never fall back to naive morph); 4× morph accumulation above `step > 0.032`.
- **Engines 0/7:** light post-osc anti-alias LP (~12.8 kHz cap) when `step > 0.032`.
- **808 engines:** omit inharmonic `1.3×` drift mod; phonk macro-dirt crush unchanged vs pass #3 (grit send-back ≥ 0 dB).

## Measured gain (parent = pass #3 / this branch baseline)

| Scenario | Baseline alias residual | After | Δ |
|----------|-------------------------|-------|---|
| `alias_supersaw` | −31.26 dB | −32.86 dB | **+1.60 dB** |
| `alias_wavetable` | −23.21 dB | −27.04 dB | **+3.83 dB** |
| `phonk_dist_808` | −1.09 dB | −1.08 dB | +0.01 dB |
| **Mean (3 probes)** | **−18.52 dB** | **−20.33 dB** | **+1.81 dB** |
| **Mean (lead only: supersaw + wavetable)** | **−27.24 dB** | **−29.95 dB** | **+2.71 dB** |
| CPU 16-voice | 2.99 ms/blk | ~3.0 ms/blk | within budget |

Phonk send-back (sustain 35–55%, f ≥ 400 Hz): `highband_delta_db` **+0.02 dB** (grit preserved vs pass #3 parent).

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

python3 tools/elite_pass_measure.py --tag baseline --out-dir docs/elite-pass/pass4
# apply DSP on cursor/trap-lord-elite-pass-4-a1ba
python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass4 \
  --plot-against docs/elite-pass/pass4/wav/baseline
```

Evidence: `metrics_baseline.json`, `metrics_after.json`, `plots/*_spectrum.png`, `wav/{baseline,after}/*.wav` (peak-normalized to **−0.5 dBFS**).