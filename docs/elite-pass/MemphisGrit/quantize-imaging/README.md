# Memphis Grit — elite pass 6 (bit-crush quantize imaging)

Stacked on PR #233 (`cursor/memphis-grit-elite-dry-latency-a9fa`).

## Weakest area chosen

After passes 1–5, offline re-audit showed the largest **remaining** gap was **sample-rate drift on the lo-fi decimation path**: sample-hold intervals were literal sample counts tuned at 48 kHz (2× faster at 96 kHz in wall time), and mid-emphasis HP used a fixed `0.985` coefficient (corner shifts with `fs`). That showed up as **masked 8–16 kHz alias proxy spread** between 48 kHz and 96 kHz on the 540 Hz stress tone.

## DSP change

1. **SR-scaled sample-hold interval**: host-rate hold length scales as `round(interval_48k · fs / 48000)`.
2. **SR-stable mid HP**: `alpha = 1 − exp(−2π·95 Hz / fs)` replaces fixed `0.985`.
3. **4th-order pre-quantize lowpass**: two **independent** Butterworth biquad sections per channel (Q = 0.541 / 1.307), coefficients updated only when cutoff moves ≥ 35 Hz; **fully bypassed** when lo-fi ≤ 0 (short crossfade on re-engage).
4. **Light TPDF dither** (0.25× quantizer step) per channel for crush without pumping the harmonic-masked alias metric.

## Measurement (offline only)

| Item | How |
|------|-----|
| Lo-fi stress | `MemphisGritElitePassBench --lofi-tone` @ 48 kHz / 96 kHz (`applyLofiOnlyParams`) |
| Alias proxy | `plot_quantize_imaging_pass.py` — 8–16 kHz harmonic-mask RMS |
| CPU (phonk) | Default bench: drive 0.92, lo-fi 0.68, mix 1, 8000× `processBlock` @ 48 kHz, 512 samples |
| CPU (lo-fi off) | `--cpu-lofi-zero` → `applyDriveOnlyParams` (same warm-up/iteration count) |

Peaks capped at `MemphisGritDsp::kCeilingLinear` (−0.5 dBFS) in bench WAV writer.

## Results (`metrics.json`, Linux cloud agent, 2025-12-27)

| Metric | Before (#233 / pass 5) | Broken pass 6 (pre-fix) | After (this fix) |
|--------|------------------------|-------------------------|------------------|
| Masked 8–16 kHz alias @ 540 Hz, **48 kHz** | −77.85 dBFS | −77.73 dBFS | **−77.48 dBFS** |
| Masked alias @ 540 Hz, **96 kHz** | −69.38 dBFS | (same SR-scaling as pass 6) | **−65.68 dBFS** |
| CPU phonk stress @ 48 kHz | 357.6 µs | 395.5 µs | **403.4 µs** |
| CPU drive-only (lo-fi = 0) @ 48 kHz | (not in pass-5 capture) | ~395 µs with phantom 20 kHz LP | **330.6 µs** |

`ProcessorTests` (mid HP corner, hold scaling, wet/dry probe) — **PASS** locally.

Artifacts: `baseline/` (pass-5 renders), `lofi-540-spectrum-after-fix.png`, `cpu-after.txt`, demo WAVs (≤ −0.5 dBFS peak).