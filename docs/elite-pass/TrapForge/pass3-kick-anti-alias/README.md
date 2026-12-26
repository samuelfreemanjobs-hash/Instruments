# TrapForge elite pass 3 — kick HF / drive aliasing

Stacked on pass 2 (`pass2-snare-spectral` / PR #207).

## Weakest area (audit after passes 1–2)

Pass 1 enabled `tx.drive` (4× tanh) and fixed peaks; pass 2 improved snare spectral shaping. Kick **`kick_alias_above_8k_vs_fund_db`** stayed at **~−54 dB** (≈ **+21 dB** worse than pre-drive baseline **−75 dB** in pass 1 evidence) — the largest remaining measurable sound-quality gap, dominated by beater HF and non-interpolated saturation.

## Change

- **4× internal oscillator rate** for kick body/sub/beater, box downsample to 48 kHz.
- **Beater** band-limited (~5.2 kHz one-pole @ OS rate) and slightly shortened.
- **8× linear interpolated** tanh drive on the kick bus (shared ceiling normalize).

Snare / 808 render paths unchanged from pass 2.

## Reproduce

```bash
cmake --build build --target TrapForgeEliteMeasure TrapForgeTests TrapForge_VST3
OUT=docs/elite-pass/TrapForge/pass3-kick-anti-alias
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" > "$OUT/before_measure.json"
./build/disklordz/trap-forge/plugin/TrapForgeEliteMeasure --out "$OUT" --after > "$OUT/after_measure.json"
python3 disklordz/trap-forge/tools/plot_pass3_kick.py
ctest --test-dir build -R TrapForge --output-on-failure
```

## Measured gate (offline, 48 kHz / 512 proxy)

| Metric | Before (legacy kick) | After | Δ |
|--------|---------------------|-------|---|
| `kick_alias_above_8k_vs_fund_db` | −54.34 dB | −64.69 dB | **−10.34 dB** |
| Kick demo peak (ffmpeg) | −0.5 dBFS | −0.5 dBFS | OK |
| `kick_only_cpu_pct_48k_512` | 19.13% | 48.68% | +29.6 pt (OS kick path only) |
| `estimated_cpu_pct_48k_512_one_voice` | 42.00% | 43.64% | +1.6 pt |
| Snare wire prominence / bands | (pass 2) | unchanged | 0 |

Snare / 808 fields in `metrics.json` match pass 2 after render (no regression).

Artifacts: `demo_kick_before.wav`, `demo_kick_after.wav`, `demo_kick_before_after_spectrum.png`, `metrics.json`.