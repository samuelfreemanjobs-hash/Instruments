# TrapForge elite pass 4 — 808 pitch-glide HF / drive aliasing

Stacked on pass 3 (`pass3-kick-anti-alias` / PR #228, branch `cursor/trapforge-kick-antialias-pass3-330a`).

## Weakest area (audit after passes 1–3)

Pass 3 brought **`kick_alias_above_8k_vs_fund_db`** to ~**−64.7 dB**. The largest remaining **full-render** alias metric on the pass-3 stack was **`glide_alias_above_6k_vs_fund_db`** at **~−53.0 dB** on `MIKE808_GLIDE` — same ballpark as the pre-fix kick, driven by rapid pitch glide + `tx.drive` saturation without band-limited oversampled synthesis.

## Change

- **4× internal oscillator rate** during 808 pitch glide (trapezoidal phase at OS rate, box downsample).
- **4× linear interpolated** tanh drive on the 808 bus (shared ceiling normalize with kick/snare).

Kick / snare render paths unchanged from pass 3.

## Reproduce

```bash
cmake --build build --target TrapForgeEliteMeasure TrapForgeEliteTests TrapForgeTests TrapForge_VST3
OUT=docs/elite-pass/TrapForge/pass4-808-glide-anti-alias
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" > "$OUT/before_measure.json"
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" --after > "$OUT/after_measure.json"
python3 disklordz/trap-forge/tools/plot_pass4_808.py
ctest --test-dir build -R TrapForge --output-on-failure
```

## Measured gate (offline, 48 kHz / 512 proxy)

| Metric | Before (legacy 808 glide) | After | Δ |
|--------|---------------------------|-------|---|
| `glide_alias_above_6k_vs_fund_db` | −53.04 dB | −60.63 dB | **−7.59 dB** |
| `kick_alias_above_8k_vs_fund_db` | −64.68 dB | −64.68 dB | 0 |
| Snare wire prominence / bands | (pass 2) | unchanged | 0 |
| `glide808_only_cpu_pct_48k_512` | 58.65% | 111.80% | +53.1 pt (OS 808 path only) |
| `estimated_cpu_pct_48k_512_one_voice` | 56.66% | 57.31% | +0.65 pt |

`TrapForgeEliteTests` enforces ≥5 dB improvement on the glide alias gate and guards kick/snare regressions.

Artifacts: `demo_808_glide_before.wav`, `demo_808_glide_after.wav`, `demo_808_glide_before_after_spectrum.png`, `metrics.json`.