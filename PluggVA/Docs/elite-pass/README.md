# Plugg VA — elite sound pass evidence (stacked passes)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus (latest: continuous improvement pass #6)

**High-note square unison aliasing** — pass #5 hardened detuned saw stacks; **square** (common in phonk/trap factory presets) still relied on **2× boxcar-averaged polyBLEP** when the pitch blend was active. At 96 kHz that left **more** non-harmonic HF than the pass #5 baseline on the same five-voice D#6 stress (MIDI 93, spread 38¢). Pass #6 adds **Fourier odd-harmonic band-limited square** (partial sum up to `min(floor(0.45·sr/f₀), 96)` odd terms, ±1 polarity matched to polyBLEP) in the same smoothstep blend path as saw. Offline A/B uses `setPass5SquareUnisonBaselineForMeasurement` for the before path.

Primary metric: `pass6_primary_improvement_delta_db` = `square_osc_alias_floor_delta_db` at 44.1 kHz, with matching ≥2 dB gains at 48 and 96 kHz. NH-HF suppression and harmonic-matched HF alias ratio are co-reported. CPU: `cpu_us_per_sample_16v_pass5_square_48k` vs `cpu_us_per_sample_16v_pass6_square_48k`. Pass #5 saw metrics remain for regression.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Summary + pass #6 square unison + multi-rate + CPU |
| `spectrum_unison_square_before_after.png` | Square supersaw FFT + delta panel |
| `demo_*_unison_square_*.wav` | −0.5 dBFS peak square unison demos |
| Earlier pass WAVs/PNGs | Drive, filter zip, cutoff steps, saw unison, self-osc |