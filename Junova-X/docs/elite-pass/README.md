# Junova-X elite sound pass evidence

Offline renders and plots for measurable DSP quality (no DAW claims).

## Latest pass (`pass-20261212`)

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