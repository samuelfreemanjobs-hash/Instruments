# Junova-X elite sound pass evidence

Offline renders and plots for measurable DSP quality (no DAW claims).

## Latest pass (`pass-20261231`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **HPF bypass off + release-tail filter attack** | Unresolved PR #245 P2 (Codex): instant HPF bypass + missing filt retrigger on release-tail same-note hits | `hpf-bypass-off-before.wav`, `release-retrig-filt-before.wav` | Fade-complete bypass + filt `noteOn` on release-tail (`*-after.wav`) — metric JSON in folder |

Regenerate:

```bash
cmake --build build -j --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261231
python3 Junova-X/tools/plot_hpf_bypass_off.py Junova-X/docs/elite-pass/pass-20261231 0.5
python3 Junova-X/tools/plot_release_retrig.py Junova-X/docs/elite-pass/pass-20261231 0.22
```

## Previous pass (`pass-20261227`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **Master HPF engage (trap noise wash)** | After chorus/VCF fixes, noise+HPF step still had the most headroom vs 22 ms mix-only | `hpf-step-before.wav` | 72 ms mix + block-rate cutoff slew (`hpf-step-after.wav`) — `hpf-step-metrics.json` |

## Earlier pass (`pass-20261223`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **BBD chorus II sidebands** | Most excess 5.5–16 kHz energy after passes #1–#4 | `chorus-ii-before.wav` | SR-aware wet/clock LP (`chorus-ii-after.wav`) — `chorus-mod-metrics.json` |

Regenerate:

```bash
cmake --build build -j --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261223
python3 Junova-X/tools/plot_chorus_mod.py Junova-X/docs/elite-pass/pass-20261223
```

## Previous pass (`pass-20261219`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **VCF cutoff/res zipper** | Block-rate param+coeff snap vs ship path | `vcf-zipper-before.wav` | **8 ms** + ladder coeff slew (`vcf-zipper-after.wav`); **28 ms-only** reference `vcf-zipper-slow-28ms.wav` — see `vcf-zipper-metrics.json` |

Regenerate:

```bash
cmake --build build -j --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261219
python3 Junova-X/tools/plot_vcf_zipper.py Junova-X/docs/elite-pass/pass-20261219
```

## Previous pass (`pass-20261216`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **Same-note legato retrigger** | After alias + voice-steal fixes, offline scan still showed **+2.46 dB** worst slew on 80 ms held-note retriggers (filter ladder zeroed each time) | `retrigger-16th-before.wav`, `retrigger-metrics.json` | Preserve ladder + drift on retrig: **−13.30 dB** (`retrigger-16th-after.wav`), **+15.76 dB** smoother |

Regenerate:

```bash
cmake --build build --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261216
python3 Junova-X/tools/plot_retrigger.py Junova-X/docs/elite-pass/pass-20261216 0.08
```

## Previous pass (`pass-20261214`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **Poly voice steal** | #159 smart-steal tie-break stole the **newest** voice at equal sustain — **2.27 dB** worse 7th-note click vs hard steal | `voice-steal-metrics.json` (`pr159_smart_steal_regression_db`: **−24.22 dB**) | Oldest-voice tie-break + release-tail preference: **−26.49 dB** (`voice-steal-after.wav`) |

Regenerate:

```bash
cmake --build build --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261214
python3 Junova-X/tools/plot_voice_steal.py Junova-X/docs/elite-pass/pass-20261214 3.3
python3 Junova-X/tools/plot_filter_alias.py Junova-X/docs/elite-pass/pass-20261214
```

## Previous pass (`pass-20261212`)

| Area | Why chosen | Before | After |
|------|------------|--------|-------|
| **PWM / pulse aliasing (C7 dry)** | Weakest harmonic margin in the scan after saw mips were already ≥105 dB: naive square PWM **23.4 dB** vs fund | `pwm-c7-before.wav`, `pwm-spectrum-metrics.json` | FFT mip `pulsePwm` **109.8 dB** (`pwm-c7-after.wav`) |
| Filter nonlinear OS (bonus) | Resonant sweep @ `oversampleMode=0` | `filter-sweep-before.wav` | Adaptive 2×/4× ZDF OS (`filter-sweep-after.wav`, `filter-alias-metrics.json`) |

Regenerate:

```bash
cmake --build build --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261212
python3 Junova-X/tools/plot_elite_spectrum.py Junova-X/docs/elite-pass/pass-20261212 2093.0
python3 Junova-X/tools/plot_filter_alias.py Junova-X/docs/elite-pass/pass-20261212
python3 Junova-X/tools/plot_voice_steal.py Junova-X/docs/elite-pass/pass-20261212 3.3
```

CPU benchmark: `cpu-benchmark.txt` in the pass folder (`JunovaEliteProof`, 6-voice chord, 400×512 samples @ 44.1 kHz).