# Plugg VA — elite sound pass evidence (stacked passes)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus (latest: continuous improvement pass #5)

**High-note unison / supersaw aliasing** — passes #1–#4 hardened drive OS, filter tracking, and macro hygiene; the remaining gap on PR #224 was **detuned five-voice saw stacks** folding non-harmonic energy. Pass #5 keeps PR #224 behavior via `PolyBlepOscillator::pass4Process` / `setPass4UnisonOscForMeasurement`. Production uses **pitch-aware band-limited saw** (rising-saw polarity matched to polyBLEP; Fourier partials up to `min(floor(0.45·sr/f₀), 96)` via harmonic recurrence) blended in via smoothstep on phase increment plus unison bias. **Square, pulse, and triangle** still use **2× boxcar-averaged polyBLEP** when the blend is active (not additive band-limiting). No output lowpass and no Hz hard gate.

Automated gate: `PluggVATests` sweeps MIDI 24–96 for RMS flatness (E4 / crossfade band vs pass #4) and low-unison brightness vs pass #4.

Primary metric: `pass5_primary_improvement_delta_db` = `osc_only_alias_floor_delta_db` (10·log₁₀ harmonic/alias energy, unison-aware bins, MIDI 93 five-voice saw isolation). Full-chain lead stress: `unison_hf_alias_delta_db` with harmonic-brightness matching. CPU at 48 kHz: `cpu_us_per_sample_16v_pass4_osc_48k` vs `cpu_us_per_sample_16v_pass5_osc_48k`. Earlier pass metrics remain for regression.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Summary + pass #5 unison + 48 kHz CPU + filter tracking |
| `spectrum_unison_lead_before_after.png` | Supersaw FFT + delta panel |
| `demo_*_unison_lead_*.wav` | −0.5 dBFS peak lead demos |