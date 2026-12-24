# Elite pass 2026-12-23 — BBD chorus (pass #5, rework vs #218)

Stacked on [#218](https://github.com/samuelfreemanjobs-hash/Instruments/pull/218) (`cursor/junova-x-elite-chorus-mod-feba`).

## Weakest remaining area

After earlier elite passes, **Chorus I+II** still carried audible **2.5–5.5 kHz** intermodulation from dual BBD paths, and **#218’s fixed wet/clock coefficients** let excess **5.5–12 kHz** sidebands grow at 48/96 kHz (coefficients meant for 44.1 kHz).

## Fix (no GUI)

- **Honest A/B baseline:** `measurementLegacyChorus` reproduces **#218** (Hermite reads, wet **0.14**, clock **0.06**, per-sample shared tap-II wet state copy). No fabricated linear/unfiltered path.
- **Ship path:** sample-rate-aware wet and clock one-pole cutoffs (same Hz as 0.14 / 0.06 @ 44.1 kHz reference).
- **Mode 3 ship:** dedicated `wetLpL2_` / `wetLpR2_` storage with #218-style reseed from tap I each sample; tap II uses a **0.76×** wet cutoff (still SR-aware) to trim 2.5–5.5 kHz intermod without breaking 5.5–10 kHz parity @ 44.1 kHz.

## Before / after (harness fixtures, peak ≤ −0.5 dBFS)

Metrics are **vs fundamental** (dB); positive Δ = cleaner. Values come from `chorus-mod-metrics.json` after running the harness below.

| Check | Before (#218 flag) | After (pass #5) | Intent |
|--------|-------------------|-----------------|--------|
| Chorus II 5.5–10 kHz @ 44.1 kHz | parity row | ≤ 2% linear energy vs baseline | HF not worse |
| Chorus I+II 5.5–10 kHz @ 44.1 kHz | see JSON | parity | HF not worse |
| Chorus I+II 2.5–5.5 kHz @ 44.1 kHz | see JSON | ≥ ~2% less intermod | audible win |
| Chorus II 5.5–10 kHz @ 48 kHz | see JSON | ≤ baseline | SR-aware wet/clock |
| Chorus II 5.5–12 kHz @ 96 kHz | see JSON | cleaner than fixed 0.14 | SR-aware wet/clock |

Artifacts: `chorus-{ii,i-ii}-{before,after}.wav`, `chorus-ii-{48,96}k-{before,after}.wav`, `chorus-mod-metrics.{txt,json}`, `chorus-mod-spectrum.png`, `chorus-ii-{44k-parity,48k,96k}-spectrum.png`, CPU lines in metrics.

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof JunovaXSynthEngineTests JunovaX_VST3
./build/Junova-X/JunovaXSynthEngineTests
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261223
python3 Junova-X/tools/plot_chorus_mod.py Junova-X/docs/elite-pass/pass-20261223
ctest -R JunovaX --test-dir build --output-on-failure
python3 scripts/vst/run_pluginval.py --plugin build/Junova-X/JunovaX_artefacts/Release/VST3/Junova-X.vst3 --strictness 5
bash tests/golden/verify_junova_golden.sh
```

## Checks (no DAW)

- `JunovaXSynthEngineTests` — chorus HF parity / intermod / 48k & 96k guards + peak ceiling
- Golden WAVs updated when chorus DSP output shifts