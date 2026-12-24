# Plugg VA — elite sound pass evidence (stacked passes)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus (latest: continuous improvement pass #5)

**High-note unison / supersaw aliasing** — passes #1–#4 hardened drive OS, filter tracking, and macro hygiene; the weakest remaining measurable gap on PR #224 was **five-voice detuned saw stacks above ~520 Hz** (rave/plugg leads), where summed polyBLEP saws still fold HF energy when voices beat together. Pass #5 keeps PR #224 behavior via `Voice::setPass4UnisonOscPath` (no HF guard) for honest offline A/B vs production, and adds a **pitch-aware one-pole HF guard** on the unison mix (≥2 voices) and osc2 when fundamental ≥ 520 Hz.

Primary metric: `pass5_primary_improvement_delta_db` = `unison_nonharmonic_hf_suppression_db` (pass #4 − pass #5 **non-harmonic** 5.2–20 kHz power on MIDI 93 five-voice stress at 44.1 kHz). Ratio metrics are reported for context; CPU uses `pass5_cpu_ratio_vs_pass4_osc` (no absolute µs gates). Earlier pass metrics remain in the harness for regression.

Earlier stacked work (still exercised by this harness):

1. **Drive aliasing** — PR #173 hold 2× tanh vs **JUCE equiripple half-band 2×/4×** (pitch-aware) on the production drive stage.
2. **Filter resonance (pass #2–#4)** — TPT SVF resonance tracking vs pass #3 ZDF integrator.
3. **Blockwise parameter zipper + note-on clicks (pass #3)** — macro slew, anti-click, smarter voice steal behind `SynthParams::smoothFilterCutoff`.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Summary + pass #5 unison + matrix + CPU + filter tracking |
| `spectrum_unison_lead_before_after.png` | G6 5-voice saw FFT + delta panel |
| `demo_*_unison_lead_*.wav` | −0.5 dBFS peak supersaw lead demos |
| `spectrum_filter_selfosc_before_after.png` | Self-osc FFT + delta panel |
| `drive_matrix.json` / heatmap | Per-cell HF alias vs signal |

## CPU

`cpu_us_per_sample_16v_pass5_osc` vs `cpu_us_per_sample_16v_pass4_osc` — Linux Release, 16-voice offline render (ratio gated, not absolute µs).