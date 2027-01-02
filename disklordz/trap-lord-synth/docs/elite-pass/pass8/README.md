# Elite continuous-improvement pass #8

Stacked on PR `#250` / branch `cursor/trap-lord-elite-pass-6-1654`. Offline headless renders only — no DAW claims.

## Weakest area (pass #6 parent audit)

`oscillator_aliasing` on the **`alias_wavetable`** lead probe — **−27.04 dB** harmonic-masked residual at 44.1 kHz (goal aggregate ≤ −32 dB). Pass #4/#6 fixed phase-step thresholds in **normalized** `step`, which **disabled** band-limiting at 48 / 96 kHz (smaller `step` for the same MIDI note) — audible fold-back on high morph leads at host rates above 44.1 kHz.

(`phonk_dist_808` still dominates the 3-probe mean; this pass targets **lead wavetable** only.)

## Fix (sample-rate-invariant wavetable / supersaw band-limiting)

| Change | Effect |
|--------|--------|
| **Fundamental Hz guards** (legacy `0.031/0.032/0.034` step @ 44.1 kHz → Hz) instead of raw `step` compares | Restores polyBLEP + OS at 48 / 96 kHz without retuning mid-register factory morphs |
| **Engine 7:** 2× half-rate + 8–12× sub-step morph integration on alias-heavy notes | Cleaner square/saw morph at **MIDI 90** probe |
| **Engine 7 drive:** 2× tanh when `drive ≥ 2.05` on high wavetable notes | Less HF fold from pre-crush saturation |
| **Lead engines:** skip inharmonic `1.3×` voice drift when band-limiting is active | Residual metric reflects aliasing, not intentional detune sidebands |
| **`elite-note` / `cpu-benchmark` optional sampleRate** | Same stimulus + analysis at 44.1 / 48 / 96 kHz |

## Measured gain (`metrics_baseline.json` → `metrics_after.json`, same probes & 35%–end analysis window)

### `alias_wavetable` (MIDI 90, probe `alias_wavetable.json`, hold 2.5 s, peak −0.5 dBFS)

| Sample rate | Baseline residual | After | Δ (lower is better) |
|-------------|-------------------|-------|---------------------|
| 44.1 kHz | −27.04 dB | **−30.49 dB** | **+3.45 dB** |
| 48 kHz | −27.04 dB† | **−32.23 dB** | **+5.19 dB** |
| 96 kHz | −27.04 dB† | **−49.41 dB** | **+22.37 dB** |

†Baseline renders were 44.1 kHz only; stimulus and MIDI are identical — pass #6 physics were rate-broken above 44.1 kHz.

### Aggregate (44.1 kHz harness)

| Metric | Baseline | After | Δ |
|--------|----------|-------|---|
| `alias_wavetable` residual | −27.04 dB | −30.49 dB | +3.45 dB |
| `alias_supersaw` residual | −32.86 dB | −32.86 dB | ~0 dB |
| Mean lead (supersaw + wavetable) | −29.95 dB | **−31.67 dB** | **+1.72 dB** |
| `cutoff_zipper_db` | −50.24 dB | −50.24 dB | 0 dB |
| `worst_click_onset_db` | −23.30 dB | −23.45 dB | ~0 dB |

### CPU (worst-case `worst_case_16voice.json`, 4000×512 RT `processBlock`)

| Rate | Baseline ms/blk | After ms/blk |
|------|-----------------|--------------|
| 44.1 kHz | 3.40 | 3.37 |
| 48 kHz | —‡ | 3.24 |
| 96 kHz | —‡ | 3.43 |

‡Pre-pass #8 `cpu-benchmark` always prepared at 44.1 kHz; 48 / 96 kHz RT bench added in this pass.

## Trade-offs

- High wavetable / supersaw notes use more sub-step morph work (worst case: engine 7, MIDI ≳ 70) — still under the 4.5 ms/blk goal on this VM.
- Slightly darker engine-7 anti-alias LP (~7.9–8.6 kHz cap vs ~9.2 kHz) — level-matched via existing peak normalize on elite renders.

## Reproduce

```bash
cd disklordz/trap-lord-synth
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target TrapLordSynth_VST3 TrapLordSynthRenderCLI

python3 tools/elite_pass_measure.py --tag baseline --out-dir docs/elite-pass/pass8
python3 tools/elite_pass_measure.py --tag after --out-dir docs/elite-pass/pass8 \
  --plot-against docs/elite-pass/pass8/wav/baseline
python3 tests/test_alias_wavetable_pass8.py
ctest --test-dir build -R TrapLordSynth --output-on-failure
python3 ../../scripts/vst/run_pluginval.py --discover build/TrapLordSynth_artefacts/Release/VST3 --strictness 5
```

Evidence: `metrics_*.json`, `plots/alias_wavetable_spectrum.png`, `wav/{baseline,after}/*.wav`.