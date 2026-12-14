# Memphis Grit — elite sound pass (aliasing)

## Area chosen

**Aliasing from the nonlinear tanh drive** (saturation before bit-crush/decimation). V1 architecture explicitly had zero oversampling; sister FX (Drum Crush, Phonk Tape) already use polyphase IIR oversampling on saturation paths.

## Measurement method (offline, not DAW)

| Item | How |
|------|-----|
| Render | `MemphisGritElitePassBench` @ 48 kHz, 512-sample blocks, 4 s phonk stress (55 + 540 + 800 Hz, full wet, drive 0.88, lo-fi 0.72, mid 0.82) |
| Peak ceiling | Hard limit at `MemphisGritDsp::kCeilingLinear` (−0.5 dBFS) in bench WAV writer |
| Alias proxy | `plot_elite_pass.py`: harmonic-notch residual + **folded-alias peak** (3.5 kHz drive-only, lo-fi off, drive max) |
| CPU | Mean wall time of 8000× `processBlock` (512 samples) after 50 warm-up blocks; **% realtime** = `us/block ÷ (512/48000 s)` |

## Artifacts

| File | Description |
|------|-------------|
| `baseline/phonk-stress-before.wav` | Pre–4× OS render (main @ PR #147 behaviour) |
| `phonk-stress-after.wav` | Post-change render |
| `phonk-stress-spectrum.png` | Before/after magnitude spectrum |
| `metrics.json` | Alias proxy numbers |
| `baseline/cpu-before.txt` / `cpu-after.txt` | Bench stdout: mean µs per 512-sample block, % realtime @ 48 kHz |
| `drive-1k-spectrum.png` | Drive-tone spectrum (3.5 kHz) before/after |

## DSP change

4× polyphase IIR oversampling (`juce::dsp::Oversampling`) on the wet path around `softClip` (tanh drive); bit-crush and sample-hold remain at base rate. Host latency = oversampler group delay (**4 samples** @ 48 kHz in bench).

## Baseline numbers (measured offline, see `metrics.json`)

| Metric | Before | After | Δ |
|--------|--------|-------|---|
| Folded-alias peak (3.5 kHz drive stress) | −50.93 dBFS | −61.24 dBFS | **−10.31 dB** (lower = better) |
| HF harmonic-notch residual | −51.66 dBFS | −52.69 dBFS | −1.02 dB |
| CPU @ 48 kHz, 512 samples | 33.5 µs (0.31% RT) | 99.4 µs (0.93% RT) | +~3× (still &lt;1% RT stereo bench) |

Phonk multi-tone HF band (10–22 kHz) barely moves because bit-crush/decimation dominates that render; the **drive-only** tone isolates saturation aliasing.