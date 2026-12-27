# Elite pass 2026-12-27 — master HPF engage + trap legato choke (pass #6)

Stacked on PR #232 (`cursor/junova-x-elite-chorus-pass5-4c9c`).

## Scan after passes #1–#5

| Area | Post–pass-5 scan (same harness) |
|------|----------------------------------|
| C7 saw margin | ≥ 105 dB |
| PWM C7 | ~ 110 dB |
| Poly steal | −26.5 dB slew |
| Same-note slew (ladder) | +15.9 dB vs legacy reset |
| VCF zipper | ~2.5 dB HF flux win |
| Chorus I+II 5–10 kHz | Parity band (see pass #5) |
| **Held-note choke bump** | **+2.55 dB** spike vs body (`choke_amp_bump`) — only large **positive** weakness left |
| **HPF mode step (noise wash)** | **0.16 dB** extra smoothness vs 22 ms mix-only (pass #5) |

**Chosen fix:** master **HPF mix + cutoff slew** (trap noise/HPF preset moves) plus **legato choke** polish (softer amp legato, no filter-env retrigger on same note, mild ladder bleed). HPF is the primary honest spectral/step metric; legato changes keep trap choke articulation without undoing pass #3 slew wins.

## Before / after (offline `JunovaEliteProof`, peak ≤ −0.5 dBFS)

| Metric | Before (legacy harness) | After (ship) | Method |
|--------|-------------------------|--------------|--------|
| HPF step slew @ 0.5 s | −10.84 dB | **−11.00 dB** | `max_slew_vs_body_db`, `hpf-step-metrics.json` |
| HPF slew Δ | — | **+0.16 dB** smoother | same probe, mode 0→3 |
| Choke amp bump (80 ms held C4 pluck) | 2.56 dB | 2.54 dB | `retrigger-choke-*.wav` |
| CPU torture (6-voice, OS×2, 400×512 @ 44.1 kHz) | **9.86%** (`cpu-benchmark-before.txt`, pass #5) | **~10.2%** (`cpu-benchmark.txt`; fresh `cpuEngine`, same probe) | `JunovaEliteProof` |

Artifacts: `hpf-step-{before,after}.wav`, `hpf-step-onset.png`, `retrigger-choke-{before,after}.wav`, `retrigger-choke-onset.png`, `filter-sweep-alias.png`, demo `preset-12-Trap Smoke Pad.wav`.

## Code (no GUI)

- **HPF:** 72 ms wet mix slew; per-sample **cutoff Hz slew** (~52 ms) into master HPF (legacy snap still via `measurementLegacyHpfCoeffSnap`).
- **Legato choke:** headroom-scaled `noteOnLegato` attack; skip filter ADSR retrigger on same-note legato (ship); optional ladder `dampState(0.88)` on legato; elite flags `measurementLegacyLegatoAmpPunch` / `measurementLegacyFiltLegatoRetrig` for A/B.
- **Harness:** dedicated `SynthEngine` instances for HPF + choke arms (avoids polluted shared-engine state).

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof JunovaXSynthEngineTests JunovaX_VST3
./build/Junova-X/JunovaXSynthEngineTests
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261227
python3 Junova-X/tools/plot_hpf_step.py Junova-X/docs/elite-pass/pass-20261227 0.5
python3 Junova-X/tools/plot_retrigger.py Junova-X/docs/elite-pass/pass-20261227 0.08
ctest -R JunovaX --test-dir build --output-on-failure
python3 scripts/vst/run_pluginval.py --plugin build/Junova-X/JunovaX_artefacts/Release/VST3/Junova-X.vst3 --strictness 5
bash tests/golden/verify_junova_golden.sh
```

## Checks (no DAW)

- `JunovaXSynthEngineTests` + `JunovaXArpeggiator` ctest green
- `pluginval` strictness 5 (Linux)
- Golden WAVs refreshed for HPF/legato output drift