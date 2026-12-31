# Elite pass 2026-12-31 — PR #245 review fixes (pass #7)

Stacked on PR #245 (`cursor/junova-x-elite-pass6-43b3`).

## Scan after pass #6

Full `JunovaEliteProof` re-scan: alias (C7 ≥105 dB), PWM, poly steal (−26.5 dB slew), same-note ladder slew (+15.9 dB), VCF zipper (~2.5 dB), chorus parity, HPF engage (+0.16 dB on mode 0→3), and legato choke (+2.55 dB held bump) remain in family with pass #6.

**Unresolved PR #245 P2 findings (measurement):**

| Issue | Probe | Before (pass #6 ship) | After | Method |
|-------|-------|------------------------|-------|--------|
| **HPF bypass off** (mode → 0 while mix high) | 48 Hz wash, mode 3→0 @ 0.5 s | max slew **−12.07 dB** | **−13.73 dB** | `hpf-bypass-off-metrics.json`, `JunovaEliteProof` |
| HPF bypass Δ | — | **+1.66 dB smoother** | same | `hpf-bypass-off-onset.png` |
| **Release-tail filter attack** | poly C4 off @ 0.11 s, on @ 0.22 s, high VCF env | 2nd-hit HF proxy **−22.74 dB** | **+4.15 dB** | `release-retrig-filt-metrics.json` |
| Release-tail Δ | — | **+26.89 dB** brighter 2nd attack | @ 44.1 kHz (+6.15 dB @ 48 kHz) | `release-retrig-spectrum.png` |
| CPU torture | 6-voice chord, OS×2, 400×512 @ 44.1 kHz | **10.20%** (pass #6 head) | **9.91%** | `cpu-benchmark-before.txt` vs `cpu-benchmark.txt` |

**Chosen fix:** envelope/HPF parameter smoothing regressions from Codex review — no new DSP features.

## Code

- **HPF bypass:** do not clear `hpfActiveMode_` until wet mix has faded; retain last mode through 72 ms bypass (`measurementLegacyHpfBypassSnap` for A/B).
- **Poly release retrigger:** restart filter ADSR when same-note hits reuse a voice in release (`wasKeyDown` gate); `measurementLegacyPolyReleaseFiltBug` reproduces pass #6 behavior.

## Artifacts

- Plots: `hpf-bypass-off-onset.png`, `release-retrig-spectrum.png`
- Demo WAVs (peak ≤ −0.5 dBFS): `hpf-bypass-off-after.wav`, `release-retrig-filt-after.wav`, `demo-release-retrig-pluck.wav`

## Reproduce

```bash
cmake --build build -j --target JunovaEliteProof JunovaXSynthEngineTests JunovaXTests JunovaX_VST3
./build/Junova-X/JunovaXSynthEngineTests
ctest -R JunovaX --test-dir build --output-on-failure
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261231
python3 Junova-X/tools/plot_hpf_bypass_off.py Junova-X/docs/elite-pass/pass-20261231 0.5
python3 Junova-X/tools/plot_release_retrig.py Junova-X/docs/elite-pass/pass-20261231 0.22
python3 scripts/vst/run_pluginval.py --plugin build/Junova-X/JunovaX_artefacts/Release/VST3/Junova-X.vst3 --strictness 5
```

## Checks (no DAW)

- `JunovaXSynthEngine` + `JunovaXArpeggiator` ctest green
- `pluginval` strictness 5 (Linux)