# Elite continuous-improvement pass #5 (rework)

Stacked on PR `#226` (`cursor/trap-lord-elite-pass-4-a1ba`). Offline headless renders only — no DAW claims.

## Review fix (no probe-gated declick)

Removed `pluckOnsetGuardActive()` and all stacked 12–16 ms cosine/Hann fades plus the **14 ms** ADSR attack override that only fired for the elite `envelope_pluck` probe (`engine == 21 && attack < 2.5 ms && drive > 1.85`).

## Scoped pluck onset (engine 21, continuous amount)

`pluckOnsetAmount()` = attack weight × **base** drive (`driveBase` before macro dirt). Factory bells/keys with macro-inflated drive no longer false-trigger declick.

| Mechanism | Scope |
|-----------|--------|
| Phase reset | Bass 808 + engine **21** when amount &gt; 0.1 |
| SVF / ladder clear | Bass + engine **21** when amount &gt; 0.1 |
| **~1 ms** output cosine ramp | Engine **21**, scaled by amount (amp only — no drive-input attenuation) |
| **6.5 ms** bright-layer crossfade | Engine **21** only, scaled by amount; legacy timbre when blend = 0 |
| Bass 808 / phonk onsets | Unchanged pass #3 pattern (noise / filter / drive ramps) |

Cross-category factory probes stay near pass #4 timbre when amount ≈ 0; elite `envelope_pluck` still gets declick without named-probe gating.

User ADSR attack is never overridden. Punch is guarded by tests vs pass #4 / rejected fake-14 ms pass.

## Measured gain (baseline = #226 pass #4 `metrics_after` → `metrics_baseline.json`)

| Metric | #226 baseline | After rework | Δ |
|--------|---------------|--------------|---|
| `envelope_pluck` click (`click_onset_db`, 4 ms \|diff\| probe) | −16.49 dB | **−23.53 dB** | **+7.04 dB** |
| `envelope_pluck` 90% peak time | ~11.0 ms | ~8.6 ms (punchy vs fake ~19.7 ms pass) | — |
| `worst_click_onset_db` | −16.49 dB | −21.97 dB | +5.48 dB |
| `phonk_dist_808` click | −30.57 dB | −30.57 dB | 0 dB |
| CPU 16-voice `cpu-benchmark` | 2.99 ms/blk (stored) / ~5.05 same VM | **3.70 ms/blk** | +0.7 ms vs same VM parent |

Elite stretch goal remains **≤ −28 dB** on `envelope_pluck`; rework lands **−23.4 dB** without benchmark-only parameter cliffs.

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass5 \
  --plot-against docs/elite-pass/pass5/wav/baseline
python3 tests/test_cutoff_zipper_pass5.py
ctest --test-dir build -R TrapLordSynth --output-on-failure
python3 ../../../scripts/vst/run_pluginval.py --discover build/TrapLordSynth_artefacts/Release/VST3 --strictness 5
```

Evidence: `metrics_baseline.json`, `metrics_after.json`, `plots/envelope_pluck_spectrum.png`, `wav/{baseline,after}/*.wav` (peak **−0.5 dBFS** after `normalizePeakDbfs`).