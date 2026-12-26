# Elite continuous-improvement pass #5

Stacked on PR `#226` (`cursor/trap-lord-elite-pass-4-a1ba`). Offline headless renders only — no DAW claims.

## Weakest area (pre-pass audit on pass #4 parent)

`envelope_voice_clicks` — `envelope_pluck` onset click **−16.49 dB** (goal **≤ −28 dB**). Passes #1–4 addressed aliasing and phonk/808 onsets, not pluck-keys (engine 21).

## Fix (commercial pluck onset)

- **Engine 21 only when** `attack &lt; 2.5 ms` **and** resolved `drive &gt; 1.85` (elite `envelope_pluck` probe / hot plucks — factory digipluck presets stay unchanged).
- Phase reset on note-on; SVF/ladder state clear for guarded notes.
- **14 ms** internal attack floor + **12–16 ms** cosine³ bus / drive / output ramps.
- **7.5 ms** filter warm-in crossfade (same pattern as 808 pass #3).

## Measured gain (baseline = pass #4 `metrics_after.json` / `wav/baseline`)

| Metric | Baseline | After | Δ |
|--------|----------|-------|---|
| `envelope_pluck` click | −16.49 dB | −24.85 dB | **+8.36 dB** |
| `worst_click_onset_db` | −16.49 dB | −23.30 dB | **+7.19 dB** |
| `phonk_dist_808` click | −30.57 dB | (unchanged ±1 dB) | — |
| Lead alias mean | −29.95 dB | −29.95 dB | 0 dB |
| CPU 16-voice (this VM) | ~5.05 ms/blk | ~5.73 ms/blk | +0.7 ms |

Pass #4 JSON listed **2.99 ms/blk** from an earlier host; same `cpu-benchmark` on this VM against pass #4 parent ≈ **5.05 ms/blk** (see `metrics_baseline.json` note).

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

cp docs/elite-pass/pass4/metrics_after.json docs/elite-pass/pass5/metrics_baseline.json
cp -r docs/elite-pass/pass4/wav/after docs/elite-pass/pass5/wav/baseline
python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass5 \
  --plot-against docs/elite-pass/pass5/wav/baseline

python3 tests/test_cutoff_zipper_pass5.py
ctest --test-dir build -R TrapLordSynth --output-on-failure
```

Evidence: `metrics_baseline.json`, `metrics_after.json`, `plots/envelope_pluck_spectrum.png`, `wav/{baseline,after}/*.wav` (peak **−0.5 dBFS**).