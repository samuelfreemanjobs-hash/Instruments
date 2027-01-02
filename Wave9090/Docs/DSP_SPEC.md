# WAVE-9090 — DSP Specification

## Signal flow

```text
MIDI
 ↓
VoiceManager (16 voices)
 ↓
WavetableOsc (+ sub sine)
 ↓
Filter (ZDF 2-pole LP) — optional HP blend in destructive mode
 ↓
Circuit stage (Pristine: gentle tanh / Destructive: drive + decimator)
 ↓
Tape wobble (pitch LFO + velocity-scaled noise)
 ↓
Amp envelope
 ↓
Stereo pan / width
 ↓
Output gain + soft limiter
```

## Wavetable engine

**Decision:** 64 waves × 2048 samples, generated once at `prepareToPlay`.

**Why:** Matches Wave-style scanning without shipping PCM; presets morph via position only.

**Alternatives:** Runtime FFT resynthesis (higher CPU). **Tradeoff:** Fixed bank, extensible later with import.

**Anti-aliasing:** Cubic interpolation + band-limited wave construction (harmonic series capped by table length).

## Filter

**Decision:** Trapezoidal ZDF multimode SVF with integrator feedback soft-limited via resonance-scaled `tanh` (JD Upgraded TVF pattern, clean-room reimplementation). Lowers extreme resonance peak gain and tames trap squelch HF hash without hiding drive behind a static gain cliff.

**Why (elite pass 6):** Linear pass-5 feedback was already sample-rate stable on peak gain (~0.000012 dB spread 44.1/48/96 kHz); soft limiting matches the documented analog voicing and measurably reduces trap HF harshness. Peak-gain spread widens slightly (~0.28 dB) after limiting — an accepted tradeoff, not a fix for SR drift.

**Destructive mode:** Same filter with higher drive into decimator (sample-hold + bit depth reduction).

## Tape wobble macro

**Decision:** Single macro scales: (1) slow sine pitch LFO with capstan rate modulation, (2) faster flutter LFO, (3) pink-filtered pitch wander + macro slew, (4) subtle filter-cutoff breathe, (5) noise floor gain, (6) sub detune coupling. Per-voice LFO seeds at note-on.

**Why:** Elite pass 5 measured shallow dual-sine drift; wander + breathe reads more cassette/Memphis without extra parameters.

## Oversampling

**Decision:** Destructive circuit runs through 2× (light) or cascaded 2× (heavy phonk crush) with one-pole decimation LP; sample-hold edges use sub-ms dezipper + 9 kHz pre-quantize LP.

**Why:** Elite pass 4 measured inharmonic hash on phonk 808 renders; this keeps CPU near prior 16-voice bench while reducing decimator alias.

## Voice engine

16 voices, newest-note stealing, mono legato optional via glide parameter (P0: glide time only).

**Parameter smoothing (elite pass 7):** Per-voice ~18 ms one-pole smoother on sub level (808 sine layer) in addition to cutoff/drive/crush/wt position.

**Why:** Pass 6 audit left `subLevel` unsmoothed; 64-sample host block automation produced audible steps on phonk 808 sub sweeps (harness max-jump vs sustain improves >3 dB). Filter resonance remains on SVF coefficient slew (tanh drive vs raw `filterRes` deferred).

**Destructive OS tier hysteresis (elite pass 9):** When phonk `drive` / `crush` cross the destructive oversampling tier thresholds, tier promotion/demotion uses separate enter/exit levels on the already-smoothed drive/crush values (6 ms macros) so 64-sample host automation does not flip 2×/4×/8× paths on block boundaries. `DestructOsTierTests` + `EliteMeasurements` compare against a control-rate tier bench voice.
