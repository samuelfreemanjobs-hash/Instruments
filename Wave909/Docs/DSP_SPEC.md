# WAVE-909 — DSP Specification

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

**Anti-aliasing:** Cubic interpolation + band-limited harmonic construction; five mip levels selected from playback phase increment (elite pass).

## Filter

**Decision:** Trapezoidal ZDF two-pole lowpass with tanh-limited resonance (JD Upgraded TVF pattern, clean-room reimplementation).

**Destructive mode:** Same filter with higher drive into decimator (sample-hold + bit depth reduction).

## Tape wobble macro

**Decision:** Single macro scales: (1) slow sine pitch LFO, (2) faster flutter LFO, (3) noise floor gain, (4) sub detune cents.

## Oversampling / anti-alias

**Elite pass #4:** Per-sample `SmoothedValue` for cutoff, wavetable position, and drive in `processBlock` (split-block automation / zipper probe −6 dB @ 48 kHz [measured]).

**Elite pass #3 (rework):** Corrected pitch-aware `OscillatorAntiAlias` (bypass → stronger retention as phase increment rises); pristine drive always uses `TwoTimesNonlinear` (no threshold click); destructive path stays single-rate like pass #2 for voice-steal parity; WT-scan scales down at high phase increment. Wavetable bank unchanged from pass #2 (pass #3 mip/FM rebuild regressed steal probes [measured]).

**Why:** Pass #2 metrics — weakest probe `wt_high_darkbell_c7` inharmonic alias; inverted one-pole and drive threshold caused silence/clicks [measured].

## Voice engine

16 voices, newest-note stealing, mono legato optional via glide parameter (P0: glide time only).
