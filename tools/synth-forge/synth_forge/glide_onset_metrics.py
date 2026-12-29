"""Windowed onset metrics for pitch-glide portamento (aliasing / fold energy)."""

from __future__ import annotations

import math

import numpy as np
from scipy.fft import rfft

from synth_forge.models import SynthParameters
from synth_forge.preview_dsp import _pitch_ratio_series, synthesize_preview


def instantaneous_hz_series(
    params: SynthParameters, n: int, rate: int, *, fundamental_hz: float
) -> np.ndarray:
    glide = params.pitch_glide
    ratio = _pitch_ratio_series(n, rate, glide, params.category)
    return fundamental_hz * ratio


def glide_onset_fold_db(
    samples: np.ndarray,
    rate: int,
    *,
    inst_hz_start: float,
    inst_hz_series: np.ndarray | None = None,
    window_ms: float = 35.0,
    onset_ms: float = 0.0,
) -> float:
    """Non-harmonic energy in onset window — proxy for fold/alias during glide start."""
    win = max(64, int(window_ms * 1e-3 * rate))
    start = max(0, int(onset_ms * 1e-3 * rate))
    seg = samples[start : start + win].astype(np.float64)
    if len(seg) < 64:
        return 0.0
    spec = np.abs(rfft(seg))
    freqs = np.fft.rfftfreq(len(seg), 1 / rate)
    nyq = rate * 0.5
    harm_mask = np.zeros_like(freqs, dtype=bool)
    if inst_hz_series is not None and len(inst_hz_series) >= start + win:
        inst_win = inst_hz_series[start : start + win]
        chunks = 5
        clen = max(8, win // chunks)
        for c in range(chunks):
            i0 = c * clen
            i1 = min(win, i0 + clen)
            f0c = float(np.mean(inst_win[i0:i1]))
            for h in range(1, 120):
                hf = f0c * h
                if hf >= nyq - 40:
                    break
                harm_mask |= np.abs(freqs - hf) < (18 + h * 1.1)
    else:
        f0 = max(inst_hz_start, 20.0)
        for h in range(1, 160):
            hf = f0 * h
            if hf >= nyq - 40:
                break
            harm_mask |= np.abs(freqs - hf) < (20 + h * 1.2)
    fold_band = (freqs > 1200) & (freqs < nyq - 80) & (~harm_mask)
    total_e = float(np.sum(spec**2) + 1e-12)
    fold_e = float(np.sum(spec[fold_band] ** 2))
    return float(10 * math.log10(fold_e / total_e))


def render_with_legacy_percentile_bl(
    params: SynthParameters,
    duration: float,
    rate: int,
    fundamental_hz: float,
) -> np.ndarray:
    """Pass #4 regression: harmonic cap from 8th-percentile glide pitch (onset alias)."""
    import numpy as np

    from synth_forge.preview_dsp import (
        _integrated_phase,
        _onset_declick_env,
        _pitch_ratio_series,
        adsr_envelope,
        bandlimited_wave,
        map_filter_cutoff_hz,
        _biquad_lowpass,
    )

    n = int(rate * duration)
    glide = params.pitch_glide
    pitch_ratio = _pitch_ratio_series(n, rate, glide, params.category)
    f0 = fundamental_hz
    inst_hz = f0 * pitch_ratio
    phase = _integrated_phase(f0, pitch_ratio, rate)
    phase2 = _integrated_phase(f0 * (1.0 + params.detune * 0.06), pitch_ratio, rate)
    f0_bl = float(np.percentile(inst_hz, 8))
    inst_hz2 = f0 * (1.0 + params.detune * 0.06) * pitch_ratio
    f0_bl2 = float(np.percentile(inst_hz2, 8))
    osc1 = bandlimited_wave(phase, params.osc1_wave, max(f0_bl, 20.0), rate)
    osc2 = bandlimited_wave(phase2, min(1.0, params.osc2_wave * 1.1), max(f0_bl2, 20.0), rate)
    mix = (osc1 + osc2 * params.osc2_wave) * 0.5
    cat = params.category.lower()
    if any(k in cat for k in ("808", "sub", "trap_808")):
        sub_phase = _integrated_phase(f0 * 0.5, pitch_ratio, rate)
        sub = np.sin(sub_phase).astype(np.float32)
        mix = mix * 0.55 + sub * 0.45
    env = adsr_envelope(
        n, rate, params.amp_attack, params.amp_decay, params.amp_sustain, params.amp_release
    )
    mix = mix * env * params.master_volume
    mix *= _onset_declick_env(n, rate)
    if params.lfo_depth <= 0.02 or params.lfo_rate <= 0.01:
        mix = _biquad_lowpass(
            mix, rate, map_filter_cutoff_hz(params.filter_cutoff), params.filter_resonance
        )
    peak = float(np.max(np.abs(mix)))
    if peak > 0.84:
        mix = mix * (0.84 / peak)
    return mix.astype(np.float32)


def oversampled_reference_render(
    params: SynthParameters,
    duration: float,
    rate: int,
    fundamental_hz: float,
    *,
    os_factor: int = 4,
) -> np.ndarray:
    """High-rate preview downsampled — reference for onset fold measurements."""
    from scipy.signal import decimate

    hi = rate * os_factor
    hi_s = synthesize_preview(
        params,
        duration=duration,
        rate=hi,
        fundamental_hz=fundamental_hz,
        onset_declick=True,
        apply_pitch_glide=True,
    )
    down = decimate(hi_s.astype(np.float64), os_factor, ftype="fir", zero_phase=True)
    peak = float(np.max(np.abs(down)))
    if peak > 0.84:
        down = down * (0.84 / peak)
    return down.astype(np.float32)


def probe_cases() -> list[tuple[str, SynthParameters, float]]:
    """(label, params, fundamental_hz)."""
    slow_808 = SynthParameters(
        category="sub_808",
        pitch_glide=0.22,
        osc1_wave=0.68,
        amp_attack=0.004,
        filter_cutoff=0.85,
        master_volume=0.85,
        lfo_depth=0.0,
        lfo_rate=0.0,
    )
    fast_808 = slow_808.model_copy(update={"pitch_glide": 0.62, "osc1_wave": 0.78})
    high_lead = SynthParameters(
        category="memphis_lead",
        pitch_glide=0.52,
        osc1_wave=0.82,
        amp_attack=0.003,
        filter_cutoff=0.72,
        master_volume=0.8,
        lfo_depth=0.0,
        lfo_rate=0.0,
    )
    return [
        ("slow_808", slow_808, 55.0),
        ("fast_808", fast_808, 55.0),
        ("high_memphis", high_lead, 880.0),
    ]