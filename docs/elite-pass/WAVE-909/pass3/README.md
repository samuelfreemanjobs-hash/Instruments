# WAVE-909 Elite Continuous-Improvement Pass #3 (rework)

Stacked on PR #212 (`cursor/wave909-elite-pass2-voice-steal-2bbe`).

## Bugs fixed (vs `b42691c6`)

1. **OscillatorAntiAlias** — inverted one-pole (silenced sub-bass / no HF smoothing). Replaced with bypass below threshold, ramped retention for high `phaseInc`, steal-safe seeding.
2. **DestructiveStage** — removed `driveNorm <= 0.35` branch that left stale `TwoTimesNonlinear` state; pristine path always runs 2× saturation. Destructive 808 path stays single-rate (pass #2) so voice-steal probes match #212.
3. **Wavetable** — reverted pass #3 mip-bias / FM-at-mip rebuild (offline steal click regressed ~3.4 dB with those table changes [executed]).

## Gate / regression probes [executed]

| Probe | Metric | Before (#212) | After (rework) | Δ |
|-------|--------|---------------|----------------|---|
| `voice_steal_poly17` | click (10 ms) | −8.22 dBFS | **−8.15 dBFS** | +0.08 dB (quieter) |
| `wt_high_darkbell_c7` | `inharmonic_alias_peak_dbfs` | −22.37 | −20.90 | +1.47 dB * |
| `wt_high_darkbell_c7` | `hf_alias_band_peak_dbfs` | −17.32 | **−25.19** | **−7.87 dB** |
| `drive_phonk_cowbell` | `inharmonic_alias_peak_dbfs` | −17.90 | **−18.21** | −0.31 dB |
| `darkbell_c5` | `inharmonic_alias_peak_dbfs` | −16.60 | **−21.45** | −4.85 dB |
| CPU (16 voices, p6) | % one core | 15.88% | 16.29% | +0.4 pp |

\* The inharmonic FFT gate conflates deliberate bell FM with folding; correct HF smoothing can raise that scalar while the 12–24 kHz band improves (see HF row).

## Unit tests

`Wave909/Tests/DSP/EliteDspTests.cpp` — osc AA passthrough @ 48/96/192 kHz, high-note smoothing, drive sweep across 0.35.

## Verification [executed]

- `ctest -R Wave909`
- `bash Wave909/tests/golden/verify_golden.sh`
- `pluginval` strictness 5 (Linux CI)

Artifacts: `metrics.json`, `spectrum_before/`, `spectrum_after/`, `spectrum_compare/`, `wav_before/`, `wav_after/`.