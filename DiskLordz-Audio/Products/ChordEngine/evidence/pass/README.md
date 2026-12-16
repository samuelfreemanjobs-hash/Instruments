# CHORD ENGINE — elite pass #2 (preview poly headroom)

Pass #1 (PR #176 on `cursor/chord-engine-elite-pass-8667`) fixed oscillator aliasing and note-on attack. This pass targets the **remaining measurable weakness**: dense chord audition levels stacking toward 0 dBFS.

## Diagnosis

| Metric | Before (pass #1 branch) | Issue |
|--------|-------------------------|--------|
| `output_peak_dbfs_8voice` | **−8.37 dBFS** | Weakest headroom bar — fixed 0.15 gain per voice |
| `output_peak_dbfs_chord` (4-note) | −10.1 dBFS | Same root cause |
| Alias MIDI 84/72 | −72.6 / −67.3 dBFS | Already elite — do not regress |
| HP note-off “click” | ≈ −20.8 dBFS | **Not** a sample discontinuity (step-excess ≈ −120 dBFS) |

## Fix

- **1 / N active-voice gain** each sample (`kVoiceBaseGain / activeVoices`)
- **Smoothstep attack** (4 ms) and **ramped exponential release** (5 ms ease-in)

## Reproduce

```bash
cmake -B DiskLordz-Audio/Build/Linux -S DiskLordz-Audio -DCMAKE_BUILD_TYPE=Release
cmake --build DiskLordz-Audio/Build/Linux --target ChordEngine_PreviewSynthMetrics
./DiskLordz-Audio/Build/Linux/ChordEngine_PreviewSynthMetrics all
python3 DiskLordz-Audio/Products/ChordEngine/evidence/pass/generate_plots.py \
  --evidence-dir DiskLordz-Audio/Products/ChordEngine/evidence/pass
```

Demos under `wavs/after/` are peak-normalized to **−0.5 dBFS** for listening checks.