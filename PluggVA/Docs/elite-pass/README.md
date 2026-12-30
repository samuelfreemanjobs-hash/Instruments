# Plugg VA — elite sound pass evidence (stacked passes)

Offline measurements only (**not DAW-tested**). Regenerate:

```bash
cmake --build build -j --target PluggVAEliteMeasurements
./build/PluggVA/PluggVAEliteMeasurements PluggVA/Docs/elite-pass
python3 scripts/pluggva/plot_elite_pass_spectra.py
ctest --test-dir build -R PluggVAElitePassVerify --output-on-failure
```

## Focus (latest: continuous improvement pass #6)

**Voice steal click hygiene** — passes #1–#5 hardened drive OS, filter tracking, macro slew, and unison aliasing; the remaining gap on the stack top was **smart voice stealing** measuring *worse* than always-steal-voice-0 (pass #5 elite 11.3 dB max jump vs legacy 10.2 dB). Pass #6 keeps priority-based stealing but adds a **sample-rate-scaled output crossfade** (5.44 ms) from a **frozen `stealStartSample_`**, **coherent DSP reset** on steal, and a **single continuous amp ramp** (7.26 ms) that does **not** fall through to the normal 2.54 ms anti-click ramp. Production uses pass #6; `setPass5VoiceStealForMeasurement` reproduces pass #5 for honest A/B.

Primary metric: `pass6_primary_improvement_delta_db` = `voice_steal_max_jump_db_pass5` − `voice_steal_max_jump_db_pass6` (max adjacent-sample jump during saturated 16-voice steal bursts; higher is better). HF click band power: `voice_steal_hf_click_delta_db`. CPU at 48 kHz steal stress: `cpu_us_per_sample_16v_pass5_steal_burst` vs `cpu_us_per_sample_16v_pass6_steal_burst`. Earlier pass metrics remain for regression.

## Artifacts

| File | Description |
|------|-------------|
| `measurements.json` | Summary + pass #6 steal + retained pass #5 unison / filter / drive |
| `spectrum_voice_steal_before_after.png` | Steal-burst FFT + delta panel |
| `demo_*_voice_steal_*.wav` | −0.5 dBFS peak steal-burst demos |

# Pass #5 (stack parent)

**High-note unison / supersaw aliasing** — band-limited saw + unison bias; see `pass5_primary_improvement_delta_db` and `spectrum_unison_lead_before_after.png`.