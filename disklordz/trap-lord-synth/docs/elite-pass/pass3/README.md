# Elite continuous-improvement pass #3

Stacked on PR `#199` (`cursor/trap-lord-elite-pass-phonk-7a9b`). Offline headless renders only — no DAW claims.

## Weakest area (pre-pass audit)

`envelope_voice_clicks` — `phonk_dist_808` onset click **−12.98 dB** (goal **≤ −28 dB**). Prior passes already addressed broad elite sound (#174) and phonk grit-preserving declick (#199).

## Fix (commercial onset, grit retained)

- **8 ms** cosine bitcrush mix-in on engine 4/22 buses, with **2.5 ms** smoothed mix envelope (processor).
- **5.5 ms** cosine pre-drive ramp (dist 808 / sub 808 voices).
- **6 ms** ladder/SVF warm-in on bass notes only (dry→filtered crossfade; ladder state cleared on note-on).

Sustain high-band on `phonk_dist_808` (35–55% window, f ≥ 400 Hz) delta vs pass-2 baseline: **+0.04 dB** (unchanged grit).

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

python3 tools/elite_pass_measure.py --tag baseline --out-dir docs/elite-pass/pass3
# apply DSP patch
python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass3 \
  --plot-against docs/elite-pass/pass3/wav/baseline
```

Metrics: `metrics_baseline.json`, `metrics_after.json`. Demo WAVs under `wav/baseline` and `wav/after` (peak-normalized to **−0.5 dBFS**).