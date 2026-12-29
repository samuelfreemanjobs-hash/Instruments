"""Offline preview DSP: band-limited oscs, ADSR, LFO, smoothed resonant lowpass."""

from __future__ import annotations

import math

import numpy as np
from scipy.ndimage import maximum_filter1d
from scipy.signal import lfilter

from synth_forge.models import SynthParameters

# ~8 ms at 44.1 kHz — removes filter-cutoff zipper under LFO without dulling sweeps.
_FILTER_SMOOTH_TAU_SEC = 0.008
_ONSET_DECLICK_SEC = 0.0035
def _exp_env_segment(length: int, start: float, end: float, tau_sec: float, rate: int) -> np.ndarray:
    if length <= 0:
        return np.array([], dtype=np.float32)
    t = np.arange(length, dtype=np.float64) / rate
    tau = max(tau_sec, 1.0 / rate)
    target = end
    curve = target + (start - target) * np.exp(-t / tau)
    return curve.astype(np.float32)


def adsr_envelope(
    n: int,
    rate: int,
    attack: float,
    decay: float,
    sustain: float,
    release: float,
) -> np.ndarray:
    """Click-reduced ADSR (exponential segments). Times are 0–1 scaled to musical seconds."""
    a_len = max(1, int(max(0.001, attack * 0.45) * rate))
    d_len = max(1, int(max(0.001, decay * 0.55) * rate))
    r_len = max(1, int(max(0.001, release * 0.85) * rate))
    sustain_level = max(0.0, min(1.0, sustain))
    body = max(0, n - a_len - d_len - r_len)
    if body < int(0.05 * rate):
        body = max(0, n - a_len - r_len)
        d_len = 0

    parts: list[np.ndarray] = []
    parts.append(_exp_env_segment(a_len, 0.0, 1.0, max(attack * 0.25, 0.002), rate))
    if d_len > 0:
        parts.append(_exp_env_segment(d_len, 1.0, sustain_level, max(decay * 0.2, 0.004), rate))
    if body > 0:
        parts.append(np.full(body, sustain_level, dtype=np.float32))
    parts.append(_exp_env_segment(r_len, sustain_level if body else parts[-1][-1], 0.0, max(release * 0.35, 0.006), rate))

    env = np.concatenate(parts)
    if len(env) < n:
        env = np.pad(env, (0, n - len(env)))
    return env[:n]


def _pitch_ratio_series(
    n: int, rate: int, pitch_glide: float, category: str
) -> np.ndarray:
    """Per-sample pitch multiplier (1.0 = no glide). Trap 808 bends sharp → root."""
    glide = max(0.0, min(1.0, pitch_glide))
    if glide <= 1e-5:
        return np.ones(n, dtype=np.float64)
    t = np.arange(n, dtype=np.float64) / rate
    tau = 0.01 + glide * 0.32
    cat = category.lower()
    if any(k in cat for k in ("808", "sub", "trap_808", "xd_trap")):
        start = 1.0 + glide * 0.45
        ratio = 1.0 + (start - 1.0) * np.exp(-t / tau)
    elif "reese" in cat or ("phonk" in cat and "cowbell" not in cat):
        start = 1.0 - glide * 0.2
        ratio = 1.0 + (start - 1.0) * np.exp(-t / (tau * 1.5))
    else:
        start = 1.0 - glide * 0.14
        ratio = 1.0 + (start - 1.0) * np.exp(-t / tau)
    return ratio


def _integrated_phase(f0_hz: float, pitch_ratio: np.ndarray, rate: int) -> np.ndarray:
    inst_hz = f0_hz * pitch_ratio
    inc = 2.0 * math.pi * inst_hz / rate
    return np.cumsum(inc).astype(np.float64)


def pitch_glide_probe_metrics(
    early_hz: np.ndarray, rate: int, window_sec: float = 0.055
) -> dict[str, float]:
    """Estimate glide depth from note-on vs settled instantaneous frequency."""
    win = min(len(early_hz), max(8, int(window_sec * rate)))
    slice_hz = early_hz[:win]
    settle_start = min(len(early_hz) - win - 1, int(0.38 * rate))
    tail_hz = early_hz[settle_start : settle_start + win]
    start = float(np.mean(slice_hz))
    settle = float(np.mean(tail_hz)) if len(tail_hz) > 4 else float(early_hz[-1])
    return {
        "pitch_start_hz": round(start, 2),
        "pitch_settle_hz": round(settle, 2),
        "pitch_glide_span_hz": round(abs(start - settle), 2),
    }


def _bandlimited_wave_segment(phase: np.ndarray, morph: float, f0: float, rate: int) -> np.ndarray:
    morph = max(0.0, min(1.0, morph))
    out = np.sin(phase).astype(np.float64)
    nyq = rate * 0.5
    harm_cap = max(1, int(nyq / max(f0, 20.0)) - 1)
    morph_cpu = 96 if morph < 0.4 else 128
    max_h = harm_cap if harm_cap <= morph_cpu else min(harm_cap, morph_cpu)
    if morph <= 0.05:
        return out

    ks = np.arange(2, max_h + 1, dtype=np.float64)
    saw = out + np.sum(np.sin(ks[:, None] * phase[None, :]) / ks[:, None], axis=0)
    saw *= 2.0 / math.pi

    ks_odd = np.arange(3, max_h + 1, 2, dtype=np.float64)
    sq = out + np.sum(np.sin(ks_odd[:, None] * phase[None, :]) / ks_odd[:, None], axis=0)
    sq *= 4.0 / math.pi

    if morph < 0.5:
        t = morph * 2.0
        mixed = (1.0 - t) * out + t * saw
    else:
        t = (morph - 0.5) * 2.0
        mixed = (1.0 - t) * saw + t * sq
    return mixed


def bandlimited_wave(phase: np.ndarray, morph: float, f0: float, rate: int) -> np.ndarray:
    """Sine (0) → saw (0.5) → square (1) via additive series capped below Nyquist."""
    mixed = _bandlimited_wave_segment(phase, morph, f0, rate)
    peak = np.max(np.abs(mixed)) + 1e-9
    return (mixed / peak).astype(np.float32)


def bandlimited_wave_time_varying(
    phase: np.ndarray,
    morph: float,
    inst_hz: np.ndarray,
    rate: int,
    *,
    block: int = 128,
) -> np.ndarray:
    """Band-limited osc with harmonic cap from peak instantaneous pitch per block."""
    n = len(phase)
    if n == 0:
        return np.array([], dtype=np.float32)
    inst = inst_hz.astype(np.float64)
    if len(inst) != n:
        raise ValueError("inst_hz length must match phase")
    out = np.empty(n, dtype=np.float64)
    step = max(16, int(block))
    look = max(step // 2, 8)
    for i in range(0, n, step):
        j = min(n, i + step)
        i0 = max(0, i - look)
        j0 = min(n, j + look)
        f_peak = float(np.max(inst[i0:j0]))
        seg = _bandlimited_wave_segment(phase[i:j], morph, max(f_peak, 20.0), rate)
        out[i:j] = seg
    peak = np.max(np.abs(out)) + 1e-9
    return (out / peak).astype(np.float32)


def _inst_hz_lookahead_cap(inst_hz: np.ndarray, rate: int, *, glide: float) -> np.ndarray:
    """Peak-tracking cap so glide onsets are not band-limited at settled (lower) pitch."""
    if glide <= 0.02:
        return inst_hz
    win = max(64, int(0.012 * rate))
    return maximum_filter1d(inst_hz.astype(np.float64), size=win, mode="nearest")


def _render_oscillator_mix(
    params: SynthParameters,
    n: int,
    rate: int,
    *,
    fundamental_hz: float,
    pitch_glide: float,
    pitch_ratio: np.ndarray,
) -> np.ndarray:
    f0 = fundamental_hz
    cat = params.category.lower()
    inst = f0 * pitch_ratio
    inst_bl = _inst_hz_lookahead_cap(inst, rate, glide=pitch_glide)
    phase = _integrated_phase(f0, pitch_ratio, rate)
    phase2 = _integrated_phase(f0 * (1.0 + params.detune * 0.06), pitch_ratio, rate)
    inst2 = f0 * (1.0 + params.detune * 0.06) * pitch_ratio
    inst2_bl = _inst_hz_lookahead_cap(inst2, rate, glide=pitch_glide)
    morph1 = params.osc1_wave
    morph2 = min(1.0, params.osc2_wave * 1.1)
    use_onset_morph_taper = pitch_glide > 0.02 and morph1 > 0.5 and any(
        k in cat for k in ("808", "sub", "trap_808", "xd_trap")
    )
    if use_onset_morph_taper:
        onset_n = min(n, max(128, int(0.048 * rate)))
        morph_on1 = min(morph1, 0.26 + morph1 * 0.30)
        morph_on2 = min(morph2, 0.26 + morph2 * 0.30)
        o1_on = bandlimited_wave_time_varying(
            phase[:onset_n], morph_on1, inst_bl[:onset_n], rate, block=128
        )
        o1_body = bandlimited_wave_time_varying(
            phase[onset_n:], morph1, inst_bl[onset_n:], rate, block=128
        )
        o1 = np.concatenate([o1_on, o1_body])
        o2_on = bandlimited_wave_time_varying(
            phase2[:onset_n], morph_on2, inst2_bl[:onset_n], rate, block=128
        )
        o2_body = bandlimited_wave_time_varying(
            phase2[onset_n:], morph2, inst2_bl[onset_n:], rate, block=128
        )
        o2 = np.concatenate([o2_on, o2_body])
        xfade = max(16, int(0.0025 * rate))
        if xfade < onset_n and (len(o1) - onset_n) >= xfade:
            ramp = np.linspace(1.0, 0.0, xfade, dtype=np.float32)
            o1[onset_n - xfade : onset_n] *= ramp
            o1[onset_n : onset_n + xfade] *= 1.0 - ramp
            o2[onset_n - xfade : onset_n] *= ramp
            o2[onset_n : onset_n + xfade] *= 1.0 - ramp
    else:
        o1 = bandlimited_wave_time_varying(phase, morph1, inst_bl, rate, block=128)
        o2 = bandlimited_wave_time_varying(phase2, morph2, inst2_bl, rate, block=128)
    mix = (o1 + o2 * params.osc2_wave) * 0.5
    if any(k in cat for k in ("808", "sub", "trap_808")):
        sub_phase = _integrated_phase(f0 * 0.5, pitch_ratio, rate)
        sub = np.sin(sub_phase).astype(np.float32)
        mix = mix * 0.55 + sub * 0.45
    return mix.astype(np.float32)


def _lfo_hz(rate_norm: float) -> float:
    """Map 0–1 LFO rate to ~0.08–14 Hz for preview modulation."""
    t = max(0.0, min(1.0, rate_norm))
    return 0.08 * (175.0**t)


def _modulated_cutoff_series(
    n: int,
    rate: int,
    base_cutoff: float,
    lfo_rate: float,
    lfo_depth: float,
    t: np.ndarray,
) -> np.ndarray:
    depth = max(0.0, min(1.0, lfo_depth))
    if depth <= 1e-5:
        return np.full(n, base_cutoff, dtype=np.float64)
    hz = _lfo_hz(lfo_rate)
    mod = np.sin(2.0 * math.pi * hz * t) * depth * 0.38
    return np.clip(base_cutoff + mod, 0.03, 1.0).astype(np.float64)


def _biquad_coeffs(rate: int, cutoff_hz: float, resonance: float) -> tuple[float, float, float, float, float]:
    """RBJ lowpass; resonance 0–1 maps to Q ~0.7–10 with stability clamp."""
    cutoff_hz = max(40.0, min(cutoff_hz, rate * 0.45))
    q = 0.707 + resonance * 8.5
    w0 = 2.0 * math.pi * cutoff_hz / rate
    cos_w0 = math.cos(w0)
    alpha = math.sin(w0) / (2.0 * q)
    b0 = (1.0 - cos_w0) / 2.0
    b1 = 1.0 - cos_w0
    b2 = (1.0 - cos_w0) / 2.0
    a0 = 1.0 + alpha
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha
    return b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0


def _biquad_lowpass(samples: np.ndarray, rate: int, cutoff_hz: float, resonance: float) -> np.ndarray:
    b0, b1, b2, a1, a2 = _biquad_coeffs(rate, cutoff_hz, resonance)
    b = np.array([b0, b1, b2], dtype=np.float64)
    a = np.array([1.0, a1, a2], dtype=np.float64)
    y = lfilter(b, a, samples.astype(np.float64))
    return y.astype(np.float32)


def _cutoff_control_series(
    cutoff_norm_series: np.ndarray, rate: int, *, smooth_cutoff: bool
) -> np.ndarray:
    ctrl = cutoff_norm_series.astype(np.float64).copy()
    if not smooth_cutoff:
        return np.floor(ctrl * 63.0) / 63.0
    alpha = 1.0 - math.exp(-1.0 / (_FILTER_SMOOTH_TAU_SEC * rate))
    sm = np.empty_like(ctrl)
    y = float(ctrl[0])
    for i in range(len(ctrl)):
        y += alpha * (float(ctrl[i]) - y)
        sm[i] = y
    return sm


def _lowpass_time_varying(
    samples: np.ndarray,
    rate: int,
    cutoff_norm_series: np.ndarray,
    resonance: float,
    *,
    smooth_cutoff: bool,
) -> np.ndarray:
    """Per-sample RBJ lowpass (DF2T); filter state carries across coefficient updates."""
    n = len(samples)
    x = samples.astype(np.float64)
    ctrl = _cutoff_control_series(cutoff_norm_series, rate, smooth_cutoff=smooth_cutoff)
    out = np.empty(n, dtype=np.float64)
    z1 = 0.0
    z2 = 0.0
    for i in range(n):
        fc = map_filter_cutoff_hz(float(ctrl[i]))
        b0, b1, b2, a1, a2 = _biquad_coeffs(rate, fc, resonance)
        xi = x[i]
        yi = b0 * xi + z1
        z1 = b1 * xi - a1 * yi + z2
        z2 = b2 * xi - a2 * yi
        out[i] = yi
    return out.astype(np.float32)


def max_cutoff_control_step_hz(
    cutoff_norm_series: np.ndarray, rate: int, *, smooth_cutoff: bool
) -> float:
    """Diagnostic: largest mapped Hz step on the cutoff control (1 sample)."""
    ctrl = _cutoff_control_series(cutoff_norm_series, rate, smooth_cutoff=smooth_cutoff)
    jumps = [0.0]
    for i in range(1, len(ctrl)):
        jumps.append(
            abs(map_filter_cutoff_hz(float(ctrl[i])) - map_filter_cutoff_hz(float(ctrl[i - 1])))
        )
    return float(max(jumps))


def max_pseudo_block_output_spike(
    samples: np.ndarray, block: int = 256
) -> float:
    """Peak |diff| at block boundaries vs median interior diff (detects zi/coeff swaps)."""
    if len(samples) < block * 3:
        return 0.0
    d = np.abs(np.diff(samples.astype(np.float64)))
    interior = d[block:-block]
    if interior.size == 0:
        return 0.0
    med = float(np.median(interior)) + 1e-12
    boundary = [float(d[i]) for i in range(block - 1, len(d), block)]
    if not boundary:
        return 0.0
    return float(max(boundary) / med)


def _onset_declick_env(n: int, rate: int) -> np.ndarray:
    ramp = max(4, int(_ONSET_DECLICK_SEC * rate))
    env = np.ones(n, dtype=np.float32)
    if ramp >= n:
        t = np.linspace(0.0, 1.0, n, dtype=np.float64)
        return (0.5 - 0.5 * np.cos(math.pi * t)).astype(np.float32)
    t = np.linspace(0.0, math.pi, ramp, dtype=np.float64)
    env[:ramp] = (0.5 - 0.5 * np.cos(t)).astype(np.float32)
    return env


def map_filter_cutoff_hz(cutoff_norm: float) -> float:
    """Log mapping for trap/phonk preview (80 Hz – 12 kHz at 44.1 kHz)."""
    t = max(0.0, min(1.0, cutoff_norm))
    return 80.0 * (150.0**t)


def synthesize_preview(
    params: SynthParameters,
    duration: float = 1.2,
    rate: int = 44100,
    *,
    fundamental_hz: float,
    smooth_filter: bool = True,
    onset_declick: bool = True,
    apply_pitch_glide: bool = True,
) -> np.ndarray:
    n = int(rate * duration)
    t = np.arange(n, dtype=np.float64) / rate
    f0 = fundamental_hz
    glide = params.pitch_glide if apply_pitch_glide else 0.0
    pitch_ratio = _pitch_ratio_series(n, rate, glide, params.category)
    mix = _render_oscillator_mix(
        params, n, rate, fundamental_hz=f0, pitch_glide=glide, pitch_ratio=pitch_ratio
    )

    env = adsr_envelope(
        n,
        rate,
        params.amp_attack,
        params.amp_decay,
        params.amp_sustain,
        params.amp_release,
    )
    mix *= env * params.master_volume
    if onset_declick:
        mix *= _onset_declick_env(n, rate)

    if params.lfo_depth <= 0.02 or params.lfo_rate <= 0.01:
        mix = _biquad_lowpass(
            mix,
            rate,
            map_filter_cutoff_hz(params.filter_cutoff),
            params.filter_resonance,
        )
        peak = float(np.max(np.abs(mix)))
        ceiling = 0.84
        if peak > ceiling:
            mix = mix * (ceiling / peak)
        return mix.astype(np.float32)

    cutoff_series = _modulated_cutoff_series(
        n,
        rate,
        params.filter_cutoff,
        params.lfo_rate,
        params.lfo_depth,
        t,
    )
    mix = _lowpass_time_varying(
        mix,
        rate,
        cutoff_series,
        params.filter_resonance,
        smooth_cutoff=smooth_filter,
    )

    peak = float(np.max(np.abs(mix)))
    ceiling = 0.84
    if peak > ceiling:
        mix = mix * (ceiling / peak)
    return mix.astype(np.float32)