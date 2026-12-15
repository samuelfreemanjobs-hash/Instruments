# Elite pass 2026-12-14 — poly voice steal

## Weakest area (post–#159)

Full `JunovaEliteProof` scan still shows oscillator aliasing strong (saw/PWM ≥105 dB margin after #159). The **weakest new regression** was **7th-note poly steal** in the trap-chord harness:

| Path | `max_slew_vs_body_db` @ 3.30 s |
|------|-------------------------------|
| #159 smart steal (`voice-steal-pr159-regression.wav`) | **−24.22 dB** |
| This PR (`voice-steal-fixed.wav`) | **−26.49 dB** (**+2.27 dB** smoother vs #159) |
| Legacy hard steal v0 (reference only) | **−26.49 dB** |

**Root cause:** at equal sustain levels, `findFreeVoice()` broke ties with **higher** `voiceAge`, stealing the **newest** held voice instead of the **oldest** (legacy always reused voice 0).

## Fix

1. Tie-break on **lowest** `voiceAge` (steal longest-held voice when levels tie).
2. Prefer **release tails** (`keyDown == false`) before cutting held notes.
3. Heavier weight on release tails in steal score (`×0.12` vs held).

## Other metrics (unchanged vs #159)

- PWM C7 margin: **109.8 dB** (see `pwm-spectrum-metrics.json`)
- Filter self-osc: peak **−6.73 dBFS**, FFT peak **1879 Hz** vs cutoff **1876 Hz** (`cpu-benchmark.txt`)
- CPU: **9.83%** one-core (6-voice chord, 400×512 @ 44.1 kHz, OS mode 2)

## Regenerate

```bash
cmake --build build --target JunovaEliteProof
./build/Junova-X/JunovaEliteProof Junova-X/docs/elite-pass/pass-20261214
python3 Junova-X/tools/plot_voice_steal.py Junova-X/docs/elite-pass/pass-20261214 3.3
python3 Junova-X/tools/plot_filter_alias.py Junova-X/docs/elite-pass/pass-20261214
```

Plots: `voice-steal-onset.png` (#159 vs fixed + slew zoom), `filter-sweep-alias.png` (spectrogram −120…0 dBFS).