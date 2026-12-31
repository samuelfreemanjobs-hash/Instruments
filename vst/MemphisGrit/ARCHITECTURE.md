# Memphis Grit (VST3 + Standalone)

DiskLordz FX — lo-fi distortion and vintage-sampler degradation.

## Build

```bash
./tools/build-vst.sh MemphisGrit
ctest --test-dir vst/MemphisGrit/build -R MemphisGrit --output-on-failure
```

VST3: `vst/MemphisGrit/build/MemphisGrit_artefacts/Release/VST3/Memphis Grit.vst3`

## Data flow

```
Input → (bypass? gain/ceiling only)
     → MemphisGritDsp: **dry copy delay-matched to wet OS latency** → **SR-stable** mid HP → **4× polyphase IIR oversampled** tanh drive (per-sample drive) → **cascaded 4th-order Butterworth LP** (bypassed when lo-fi = 0) + **TPDF bit crush** + **post-quant one-pole when fs > 48 kHz** → hold-decimate (**SR-scaled interval**, **SR-scaled hold crossfade**, per-sample lo-fi) → **per-sample** mix/gain → output trim
```

## Realtime / latency

- Reported plugin latency = JUCE `dsp::Oversampling` 4× path (host PDC).
- No allocation on `processBlock`; bit-crush and decimation run at base rate.

## Modules

| Path | Role |
|------|------|
| `Source/MemphisGritDsp.*` | Program chain DSP |
| `Source/PluginProcessor.*` | APVTS + bypass |
| `Source/PluginEditor.*` | Five-knob UI |
| `tests/ProcessorTests.cpp` | Headless contracts |
