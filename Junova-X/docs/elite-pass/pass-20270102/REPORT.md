# Elite pass #8 — DCO noise SR-aware low-pass

Stacked on [#232](https://github.com/samuelfreemanjobs-hash/Instruments/pull/232) (`cursor/junova-x-elite-chorus-pass5-4c9c`).

## Weakest measured area

Candidate scan on the #232 ship path (`Pass8CandidateScan`) showed **DCO noise HF rising with sample rate**: fixed per-sample **0.08** one-pole coefficients act ~560 Hz @ 44.1 kHz but climb to ~1.2 kHz effective @ 96 kHz, so the **6.5–16 kHz vs 400–2500 Hz** band ratio was **~3.7 dB hotter @ 96 kHz** than @ 44.1 kHz (not chorus/HPF/retrigger — those harness deltas were already &lt;1 dB or fixed).

## Fix

- Compute `noiseLpCoeff_` in `SynthEngine::prepare()` from **360 Hz** target (Juno-style band-limited hiss, independent of SR).
- Elite A/B baseline: `measurementLegacyNoiseLp` keeps the pre-pass **0.08** sample coefficient at every rate.

Stimulus: **noise-only**, C4 note-on, `dcoNoise=100`, filter open, chorus/HPF off; peak-normalized to **−0.5 dBFS** before spectral read.

## Before / after (HF:mid band ratio, dB — higher improvement = less excess HF)

| Sample rate | Before (legacy 0.08) | After (360 Hz SR-aware) | Improvement |
|-------------|---------------------|-------------------------|-------------|
| 44.1 kHz | −18.53 | −19.58 | **1.05 dB** |
| 48 kHz | −18.81 | −20.11 | **1.31 dB** |
| 96 kHz | −14.97 | −19.11 | **4.15 dB** |

Artifacts: `noise-{44k1,48k,96k}-{before,after}.wav`, `noise-hf-metrics.{json,txt}`, `noise-hf-spectrum.png`.

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof JunovaXSynthEngineTests JunovaX_VST3
./build/Junova-X/JunovaXSynthEngineTests
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20270102
python3 Junova-X/tools/plot_noise_hf.py Junova-X/docs/elite-pass/pass-20270102
ctest -R JunovaXSynthEngine --test-dir build --output-on-failure
python3 scripts/vst/run_pluginval.py --plugin build/Junova-X/JunovaX_artefacts/Release/VST3/Junova-X.vst3 --strictness 5
```

## Caveats

- Noise is slightly darker in the **mid band** at all rates vs legacy 0.08 @ 44.1 kHz (by design; improvement is excess **HF** vs mid reference bands, level-matched renders).
- CPU (6-voice noise-on chord, 400×512 blocks): **44.1 kHz** ~9.93% → ~10.12% (+0.2 pp); **48 kHz** ~5.03% → ~4.94% (−0.09 pp); **96 kHz** ~10.04% → ~9.75% (−0.29 pp).