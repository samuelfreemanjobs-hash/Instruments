# Elite pass 2026-12-23 — BBD chorus modulation cleanup (pass #5)

Stacked on [#218](https://github.com/samuelfreemanjobs-hash/Instruments/pull/218) (`cursor/junova-x-elite-chorus-mod-feba`).

## Weakest remaining area

After PWM (#159), voice steal (#191), legato retrigger (#206), and VCF zipper (#218), offline scans still showed **Chorus II** carrying the most excess **5.5–16 kHz** modulation sideband energy (linear delay taps + shared dual-BBD wet state on I+II).

## Fix (no GUI)

- Hermite delay reads + **7.2 kHz** sample-rate-aware wet reconstruction on each BBD tap.
- Independent wet LPF state for the second tap in **I+II** mode (was coupled through one filter state).
- Band-limited BBD clock hiss (~11 kHz smoothing, slightly lower level).
- Elite regression flag: `measurementLegacyChorus` (linear taps, unfiltered wet, shared dual-tap state).

## Before / after (fixture `ab03-chorus-ii`, A3, peak ≤ −0.5 dBFS)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Mod sideband 5.5–10 kHz vs fund | **−26.95 dB** | **−28.83 dB** | **+1.88 dB** cleaner |
| Mod sideband 10–16 kHz vs fund | **−32.86 dB** | **−36.86 dB** | **+4.00 dB** cleaner |
| Stereo width (L−R vs mid) | −1.81 dB | −1.84 dB | ~unchanged |
| CPU chorus I+II torture (3-voice, 400×512) | **4.68%** | **4.75%** | **+0.06 pp** |
| CPU poly torture (6-voice chord) | — | **9.92%** | ~same as pass #4 |

Artifacts: `chorus-ii-{before,after}.wav`, `chorus-mod-metrics.json`, `chorus-mod-spectrum.png`, `cpu-benchmark.txt`.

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

- `JunovaXSynthEngineTests` — chorus sideband guard + peak ceiling
- Golden WAVs refreshed for chorus-affected scenarios only