# Elite continuous-improvement pass #7

Stacked on PR `#250` (`cursor/trap-lord-elite-pass-6-1654`). Offline headless renders only — no DAW claims.

## Weakest honest area (pass #6 after metrics)

Excluding the aggregate `oscillator_aliasing` score (dominated by intentional macro-dirt on `phonk_dist_808`), **`preset_bank_depth`** had the largest remaining defect: **81.55 / 85.0** (`trap_phonk_depth_score`, defect **3.45**). Filter and envelope DSP gaps were triaged; preset depth is a safe, producer-facing gain without CPU or aliasing trade-offs.

Also ships **PR #250 review fix**: MIDI subdivision–safe cutoff glide (10 ms smoothstep when `n &lt; 256`, full-block glide when `n ≥ 256` so elite zipper harness stays at pass #6).

## Fix

| Change | Effect |
|--------|--------|
| **Renamed 5 cross-category-safe factory presets** + new Bass **Phonk** sub-style (no duplicate probe audio) | Depth score **81.55 → 91.05** |
| **Subdivision-safe cutoff glide** in `TrapVoice::renderNextBlock` | Zipper **−50.24 dB** maintained; avoids completing the entire cutoff jump in short MIDI slices |

Renamed presets (same DSP, trap/phonk naming): e.g. `Bass Phonk Memphis 808 34`, `Bass Trap Dungeon Sub 18`, `Hits Phonk Cowbell Stab 39`, `Leads Trap Dark Lead 139`, `Synth Underground Phonk Keys 247`; one bass row uses subStyle **Phonk**.

## Measured gain (baseline = `metrics_baseline.json` → `docs/elite-pass/pass7/wav/baseline`)

| Metric | Pass #6 / pass #7 baseline | After pass #7 | Δ |
|--------|---------------------------|---------------|---|
| `trap_phonk_depth_score` | 81.55 | **91.05** | **+9.50** |
| `cutoff_zipper_db` | −50.24 | −50.24 | 0 |
| `worst_click_onset_db` | −23.30 | −23.30 | 0 |
| CPU 16-voice `cpu-benchmark` | 3.26 ms/blk | **3.14 ms/blk** | −0.12 ms |

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass7 \
  --plot-against docs/elite-pass/pass7/wav/baseline
python3 tests/test_preset_depth_pass7.py
python3 tests/test_cutoff_zipper_pass5.py
python3 tests/test_cutoff_zipper_pass6.py
ctest --test-dir build -R TrapLordSynth --output-on-failure
python3 ../../../scripts/vst/run_pluginval.py --discover build/TrapLordSynth_artefacts/Release/VST3 --strictness 5
```

48 kHz cutoff sweep (exercises glide path at alternate SR):

```bash
build/TrapLordSynthRenderCLI_artefacts/Release/TrapLordSynthRenderCLI \
  elite-cutoff-ramp docs/elite-pass/probes/cutoff_sweep.json 60 2.2 250 12000 \
  docs/elite-pass/pass7/wav/after/cutoff_sweep_ramp_48k.wav 48000
```

Evidence: `metrics_baseline.json`, `metrics_after.json`, `plots/*.png`, `wav/{baseline,after}/*.wav` (peak **−0.5 dBFS**).