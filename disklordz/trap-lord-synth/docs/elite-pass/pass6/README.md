# Elite continuous-improvement pass #6

Stacked on PR `#240` (`cursor/trap-lord-elite-pass-5-b5f1`). Offline headless renders only — no DAW claims.

## Weakest area (pass #5 parent audit)

`parameter_smoothing` — `cutoff_zipper_db` **−39.71 dB** (goal **≤ −50 dB**). The cutoff sweep harness updates the host cutoff every 512 samples; without intra-buffer glide the SVF/TPT ladder saw stair-steps that read as HF zipper on the automation stress render.

(Oscillator aliasing still loses the aggregate defect score only because **`phonk_dist_808`** macro-dirt widens the 3-probe mean.)

## Fix (honest filter automation glide)

| Change | Effect |
|--------|--------|
| **Log-frequency cutoff glide** across each `renderNextBlock` buffer | Spreads host block steps over the buffer; continuous sweeps at any buffer size |
| **~4.5 ms resonance smoothing** per voice sample | Stops resonance co-firing zipper with fast cutoff moves |
| **Swell LFO → cutoff** only when `swellDepth > 0.012` | Removes idle 8% filter wobble on probes/presets with swell off |
| **Log ramp** in `renderNoteWithCutoffRamp` | Matches musical Hz spacing for the elite sweep probe |
| **Ladder feedback soft-clip** (`tanh` on feedback + output) | Slightly tames high-res self-ring without dulling pass #5 phonk onsets |

Pluck onset declick from pass #5 is unchanged (phase reset threshold at `pluckOnsetAmt > 0.1` retained).

## Measured gain (baseline = pass #5 `metrics_baseline.json` → `docs/elite-pass/pass6/wav/baseline`)

| Metric | Pass #5 baseline | After pass #6 | Δ |
|--------|------------------|---------------|---|
| `cutoff_zipper_db` (cutoff sweep 250→12k Hz) | −39.71 dB | **−50.25 dB** | **+10.54 dB** |
| `worst_click_onset_db` | −23.30 dB | −23.31 dB | ~0 dB |
| `envelope_pluck` click | −23.53 dB | −23.49 dB | +0.04 dB |
| `phonk_dist_808` click | −30.57 dB | −30.57 dB | 0 dB |
| CPU 16-voice `cpu-benchmark` (4000×512) | 3.01 ms/blk | **3.79 ms/blk** | +0.78 ms (still &lt; 4.5 ms goal) |
| Lead alias mean (supersaw+wavetable) | −29.95 dB | −30.00 dB | +0.05 dB |

## Trade-offs

- Wide automated cutoff moves are **~8–12 ms smoother** than raw block steps; manual knob twists at sub-block rates remain immediate because glide tracks only host stair-steps plus swell-LFO motion.
- Mild ladder `tanh` limiting can shave the sharpest self-oscillation peaks on extreme resonance; phonk/808 paths unchanged.
- CPU cost is a modest +0.8 ms median on the 16-voice chord benchmark (resonance one-pole + per-sample log cutoff path).

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass6 \
  --plot-against docs/elite-pass/pass6/wav/baseline
python3 tests/test_cutoff_zipper_pass5.py
python3 tests/test_cutoff_zipper_pass6.py
ctest --test-dir build -R TrapLordSynth --output-on-failure
python3 ../../../scripts/vst/run_pluginval.py --discover build/TrapLordSynth_artefacts/Release/VST3 --strictness 5
```

Evidence: `metrics_baseline.json`, `metrics_after.json`, `plots/cutoff_sweep_ramp_spectrum.png`, `wav/{baseline,after}/*.wav` (peak **−0.5 dBFS** after `normalizePeakDbfs`).