# WAVE-9090 elite sound pass evidence

Pass 1 (PR #172): **oscillator aliasing** (FFT mips). Pass 2 (stacked PR): **click-free voices** — release-tail retrigger + pluginval hardening. Pass 3 (stacked PR): **filter-envelope zipper** — stereo ZDF, coefficient slew, resonance smoothing. Pass 4 (stacked on #202): **destructive circuit anti-aliasing** — hold dezipper (mute-safe), improved 2× OS decimation, tiered destructive OS; phonk metrics gate **2.5–16 kHz** and **6–18 kHz** non-harmonic peaks vs fundamental. Pass 5 (stacked on pass 4): **analog tape drift** — pink wander, capstan rate modulation, per-voice LFO seeding, macro slew, filter-cutoff breathe; gates pitch peak-to-peak + std vs legacy macro at 0.75. Pass 6 (stacked on pass 5): **filter resonance soft limiting** — smooth-knee SVF integrator `tanh` feedback (stage 1 only), tames high-Q peak gain and trap squelch HF hash (pass 5 linear peak gain was already SR-flat ~0.00001 dB; spread is ~0.28 dB after). Gates resonance knee continuity, stable-median paired BenchVoice CPU vs pass 5 baseline, and 8–18 kHz residual improvement.

Pass 7 (stacked on pass 6): **sub level parameter smoothing** — 18 ms per-voice smoother so 64-sample host automation no longer steps the phonk 808 sine layer. Gates ≥1.4 dB `diffRMS/signal` and ≥3 dB max-jump vs sustain improvement on block sub sweeps, plus ≤4% CPU vs frozen pass 6 engine median.

Pass 9 (stacked on pass 7 / PR #252): **destructive OS tier hysteresis** — phonk drive/crush automation across heavy/quad/oct oversampling tiers no longer flips OS paths on 64-sample block edges (uses smoothed drive/crush with separate enter/exit thresholds). Gates ≥1 dB max-jump vs sustain improvement @ 44.1 / 48 / 96 kHz on the drive/crush square-wave harness, plus paired A/B CPU delta ≤4% @ 44.1 & 96 kHz vs control-rate tier bench voice.

Spectrum PNG plots the same harmonic-masked alias residual (not raw FFT).

See also `wave9090-pluginval-investigation.txt` and `wave9090-filter-quality-report.txt`.

## How to reproduce

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build --target Wave9090EliteMeasurements
./build/Wave9090/Wave9090EliteMeasurements   # run from repo root
python3 Wave9090/Tests/plot_elite_measurements.py
python3 Wave9090/Tests/plot_filter_zipper.py
python3 Wave9090/Tests/plot_destruct_aliasing.py
python3 Wave9090/Tests/plot_tape_drift.py
python3 Wave9090/Tests/plot_filter_resonance.py
ctest --test-dir build -R Wave9090FilterResonance
ctest --test-dir build -R Wave9090ParamSmooth
python3 Wave9090/Tests/plot_param_smooth.py
ctest --test-dir build -R Wave9090DestructOsTier
python3 Wave9090/Tests/plot_destruct_os_tier.py
```

## Artifacts in this folder

| File | Description |
|------|-------------|
| `wave9090-aliasing-report.txt` | Blackman–Harris FFT inharmonic suppression (measured offline) |
| `wave9090-aliasing-spectrum.png` | C8 morph spectrum before vs after |
| `wave9090-cpu-bench.txt` | 16-voice chord CPU (offline `VoiceManager`) |
| `wave9090-filter-quality-report.txt` | Filter-env zipper + resonance sweep metrics |
| `wave9090-filter-zipper-waveform.png` | Filter pluck opening — amplitude and \|Δsample\| |
| `audio/filt-env-pluck-before.wav` | Pre-pass filter-env pluck (peak −0.5 dBFS) |
| `audio/filt-env-pluck-after.wav` | Post-pass filter-env pluck (peak −0.5 dBFS) |
| `audio/c8-morph-before.wav` | Legacy full-band morph @ C8, peak −0.5 dBFS |
| `audio/c8-morph-after.wav` | FFT mip morph @ C8, peak −0.5 dBFS |
| `audio/c2-unison-phonk-after.wav` | Engine render, detuned unison @ C2, peak −0.5 dBFS |
| `wave9090-destruct-aliasing-report.txt` | Phonk 808 VoiceManager A/B HF-alias metrics (offline) |
| `wave9090-destruct-aliasing-spectrum.png` | Phonk 808 destructive alias residual (non-harmonic vs fund; CSVs under `/opt/cursor/artifacts` when measuring) |
| `audio/phonk-808-destruct-before.wav` | Memphis-style 808 destruct (PR #202 path), peak −0.5 dBFS |
| `audio/phonk-808-destruct-after.wav` | Pass 4 destructive anti-alias render, peak −0.5 dBFS |
| `wave9090-tape-drift-report.txt` | Pass 5 pitch drift metrics (legacy vs production tape) |
| `wave9090-pass5-metrics.json` | Pass 5 before/after JSON (pitch + CPU) |
| `wave9090-tape-drift-pitch-waveform.png` | Pitch cents trace + lo-fi spectrum |
| `audio/tape-drift-lofi-before.wav` | Lo-fi trap layer (legacy tape), peak −0.5 dBFS |
| `audio/tape-drift-lofi-after.wav` | Lo-fi trap layer (pass 5 tape), peak −0.5 dBFS |
| `wave9090-pass6-audit.txt` | Pass 6 weakest-area audit (resonance / self-osc) |
| `wave9090-filter-resonance-report.txt` | Pass 6 peak-gain SR spread + trap HF metrics |
| `wave9090-pass6-metrics.json` | Pass 6 before/after JSON (per-SR peaks, spread, HF, stable CPU) |
| `wave9090-pass6-cpu-bench.txt` | Pass 6 median CPU (warm-up 20, 51 iters) vs frozen pass 5 baseline |
| `wave9090-filter-res-harsh-spectrum.json` | Downsampled trap HF residual curves + peak metrics (plot source) |
| `wave9090-filter-resonance-spectrum.png` | Trap squelch HF residual (non-harmonic vs fund) |
| `audio/trap-res-squelch-before.wav` | High-Q trap pluck (pass 5 linear SVF), peak −0.5 dBFS |
| `audio/trap-res-squelch-after.wav` | High-Q trap pluck (pass 6 soft-limited SVF), peak −0.5 dBFS |
| `wave9090-pass7-audit.txt` | Pass 7 weakest-area audit (res/sub automation zipper) |
| `wave9090-param-smooth-report.txt` | Block-rate resonance & sub automation metrics |
| `wave9090-pass7-metrics.json` | Pass 7 before/after JSON (zipper + CPU) |
| `wave9090-pass7-cpu-bench.txt` | Pass 7 median CPU vs frozen pass 6 baseline |
| `wave9090-param-smooth-waveform.png` | Phonk sub automation \|Δsample\| before vs after (plot script uses sub demo) |
| `audio/phonk-sub-automation-before.wav` | Phonk 808 + block sub sweep (pass 6 macro), peak −0.5 dBFS |
| `audio/phonk-sub-automation-after.wav` | Same with pass 7 sub smoother, peak −0.5 dBFS |
| `wave9090-pass9-audit.txt` | Pass 9 weakest-area audit (destruct OS tier automation) |
| `wave9090-destruct-os-tier-report.txt` | Pass 9 drive/crush tier block-edge metrics |
| `wave9090-pass9-metrics.json` | Pass 9 before/after JSON (jump + paired CPU) |
| `wave9090-pass9-cpu-bench.txt` | Pass 9 paired A/B CPU (control-rate tier vs production) |
| `wave9090-destruct-os-tier-waveform.png` | Phonk drive/crush automation \|Δsample\| before vs after |
| `audio/destruct-os-tier-before.wav` | Destruct preset + block drive/crush (control-rate tier), peak −0.5 dBFS |
| `audio/destruct-os-tier-after.wav` | Same with pass 9 tier hysteresis, peak −0.5 dBFS |

## Ported from stale PR #157 (not merged)

- FFT per-octave wavetable mips + legacy comparison path
- Block `VoiceManager` render, click-reduced ADSR, ZDF multimode + parameter smoothers
- `Wave9090EliteMeasurements` harness (DSP-only; no GUI from #157)