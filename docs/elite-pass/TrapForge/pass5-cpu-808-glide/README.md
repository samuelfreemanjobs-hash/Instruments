# TrapForge elite pass 5 — 808 glide CPU recovery (stacked on pass 4)

Stacked on branch `cursor/trapforge-808-glide-pass4-8857` (pass 4 / PR #237).

## Weakest area (baseline)

Pass 4 fixed **`glide_alias_above_6k_vs_fund_db`** (~−53 → **−60.6 dB**) but raised **`glide808_only_cpu_pct_48k_512`** from **~58.7%** to **~111.8%** on the same offline harness — the dominant regression with kick/snare metrics unchanged ([`pass4-808-glide-anti-alias/metrics.json`](../pass4-808-glide-anti-alias/metrics.json)).

Pass 5 baseline (pass-4 renderer, median CPU harness on this branch):

```bash
OUT=docs/elite-pass/TrapForge/pass5-cpu-808-glide
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" > "$OUT/before_measure.json"
```

## Change

- Keep **4× internal glide oscillator** + box downsample (same as pass 4).
- On the 808 bus only: **2× interpolated tanh drive** instead of 4× (alias gate unchanged in measurement).
- **Reuse** a `thread_local` OS scratch buffer to avoid per-render heap churn in the hot path.

`render808Pass4Reference()` remains for gates and before measurements.

## Reproduce

```bash
cmake --build build --target TrapForgeEliteMeasure TrapForgeEliteTests TrapForgeTests TrapForge_VST3
OUT=docs/elite-pass/TrapForge/pass5-cpu-808-glide
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" > "$OUT/before_measure.json"
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" --after > "$OUT/after_measure.json"
python3 disklordz/trap-forge/tools/plot_pass5_cpu.py
ctest --test-dir build -R TrapForge --output-on-failure
```

CPU: **80 warmup renders**, then **40 batches × 50 renders**, report **median** batch CPU % at 48 kHz / 512-sample block budget.

## Measured (this pass)

| Metric | Before (pass-4 ref) | After | Δ |
|--------|---------------------|-------|---|
| `glide_alias_above_6k_vs_fund_db` | −60.63 dB | −60.63 dB | **0 dB** |
| `glide808_only_cpu_pct_48k_512` | 110.5% | 88.5% | **−22.0 pt** |
| `kick_alias_above_8k_vs_fund_db` | −64.68 dB | −64.68 dB | 0 |

**Honest limit:** adaptive glide-only OSC / sustain shortcuts were tried; they broke the full-render alias gate (~−53 dB). This pass recovers **~20%** of the pass-4 808-only CPU overshoot, not the full gap back to pre-pass-4 (~59%). Further wins likely need a different anti-alias strategy (e.g. BLEP/BLAMP pitch glide) without dropping the pass-4 pre-drive band-limiting effect of 4× decimated osc.

Artifacts: `demo_808_glide_before.wav`, `demo_808_glide_after.wav`, `pass5_cpu_alias_plot.png`, `metrics.json`.