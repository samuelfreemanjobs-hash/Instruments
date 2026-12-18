# TrapForge elite sound pass (measurement bundle)

Offline evidence for PR stacked on `cursor/trapforge-vst3-tooling-453b`.

## What we fixed (measured weakest area)

**Diagnosis (measured):** Factory presets expose `tx.drive` and `tx.ceiling`, but `renderDrumMono` ignored drive and let the Metro kick exceed 0 dBFS (~+1.09 dBFS peak). The 808 used a power-law glide with an **analytic df/dt discontinuity** of ~429 Hz/s at the glide stop (legacy law).

**Change:** Smoothstep-shaped 808 glide (zero analytic df/dt jump at start/end), trapezoidal phase integration, 4× oversampled tanh drive from `tx.drive`, peak normalize to `tx.ceiling`, and monophonic choke on retrigger (`voices_.clear()`).

## How to reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target TrapForgeEliteMeasure TrapForge_VST3 TrapForgeTests
ctest --test-dir build -R TrapForge --output-on-failure
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out docs/elite-pass/TrapForge            # writes before tag if you checkout pre-pass DrumRender
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out docs/elite-pass/TrapForge --after
python3 disklordz/trap-forge/tools/plot_elite_pass.py
```

Linux pluginval strictness 5:

```bash
python3 scripts/vst/run_pluginval.py --discover build/disklordz/trap-forge/plugin/TrapForge_artefacts/Release/VST3 --strictness 5
```

## Metrics summary (see `metrics.json`)

| Metric | Before | After | Notes |
|--------|--------|-------|-------|
| Kick peak (dBFS) | +1.09 | −0.10 | **measured** — ceiling now honored |
| `tx.drive` in render | off | on (4× OS tanh) | **measured** |
| Smooth glide analytic df/dt jump (Hz/s) | 429 | 0 | **measured** (analytic on legacy vs smooth law) |
| CPU proxy @ 48 kHz / 512 (one voice) | ~12% | ~30% | **measured** — offline render cost with OS drive |
| Glide-end Δsample (normalized, ±2 ms) | ~0.011 | ~0.037 | **measured** — worse after drive raises level at glide end; not claimed as glide win |

**Honest gain:** Peak/headroom and preset contract fixes are **>1 dB** on kick and clearly audible-inferred for saturation. The glide law fix removes the **429 Hz/s** analytic discontinuity; normalized sample jumps at glide end are **not** improved once drive is enabled (harmonics + level). Alias vs fundamental above 8 kHz on kick rises ~21 dB with intentional saturation (expected; still **measured**, not foldback aliasing benchmark).

## Artifacts

- `demo_*_{before,after}.wav` — ≤10 s mono demos @ 48 kHz
- `demo_*_*_spectrum.png` — FFT overlays for kick and 808 glide
- `before_measure.json`, `after_measure.json` — raw harness output