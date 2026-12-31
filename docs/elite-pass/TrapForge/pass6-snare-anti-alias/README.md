# TrapForge elite pass 6 — snare HF / drive aliasing

Stacked on pass 5 (PR #249 / `pass5-cpu-808-glide`).

## Weakest area (audit after passes 1–5)

| Metric (48 kHz) | Snare | Kick | 808 glide |
|-----------------|-------|------|-----------|
| Primary alias gate | **`snare_alias_above_4k_norm_db` −22.58 dB** | `kick_alias_above_8k_vs_fund_db` −64.68 dB | `glide_alias_above_6k_vs_fund_db` −60.63 dB |
| CPU hotspot | snare_only ~7.9% | — | glide808 ~88.5% |

Snare HF energy above 4 kHz (normalized) was **~38–42 dB weaker** than kick/glide alias gates — the largest remaining sound-quality gap on the pass-5 stack. Pass 5 intentionally left the snare renderer unchanged.

## Change

- **4× internal synthesis** for membrane, noise, wire BP, and air HP; box downsample to host rate.
- **4× interpolated tanh drive** on the snare bus (same pattern as kick / 808).
- **`renderSnarePass5Reference()`** kept for gates and pass-6 “before” benchmarks.
- Kick and 808 paths unchanged from pass 5.

## Reproduce

```bash
cmake --build build --target TrapForgeEliteMeasure TrapForgeEliteTests TrapForgeTests TrapForge_VST3
OUT=docs/elite-pass/TrapForge/pass6-snare-anti-alias
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" > "$OUT/before_measure.json"
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" --after > "$OUT/after_measure.json"
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" --sample-rate 44100 > "$OUT/before_measure_44100.json"
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" --after --sample-rate 44100 > "$OUT/after_measure_44100.json"
python3 disklordz/trap-forge/tools/plot_pass6_snare.py
ctest --test-dir build -R TrapForge --output-on-failure
python3 scripts/vst/run_pluginval.py --discover build/disklordz/trap-forge/plugin/TrapForge_artefacts/Release/VST3 --strictness 5
```

## Measured (offline)

| Metric | Before (pass-5 ref) | After | Δ |
|--------|---------------------|-------|---|
| `snare_alias_above_4k_norm_db` @ 48 kHz | −22.58 dB | −29.19 dB | **−6.61 dB** |
| `snare_alias_above_4k_norm_db` @ 44.1 kHz | (see `metrics.json`) | −29.46 dB | improved |
| `snare_body_vs_alias_above_4k_db` | −16.71 dB | −24.94 dB | −8.23 dB |
| `snare_wire_peak_prominence_1p5_4k_db` | 20.78 dB | 18.46 dB | −2.32 dB (still ≥ 18 gate) |
| `snare_only_cpu_pct_48k_512` | 7.94% | 16.56% | +8.6 pt |
| Kick / 808 alias & CPU | pass-5 values | unchanged | 0 |

Artifacts: `pass6_snare_alias_plot.png`, `demo_snare_before.wav`, `demo_snare_after.wav`, `metrics.json`.

`TrapForgeEliteTests` enforces ≥3 dB improvement on `snare_alias_above_4k_norm_db` vs pass-5 ref at 48 kHz and 44.1 kHz, ≥5 dB on body-vs-alias, wire prominence ≥18 dB, and prior kick/glide gates.