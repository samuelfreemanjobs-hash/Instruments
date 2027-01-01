"""Offline preview DSP: band-limited oscs, ADSR, LFO, smoothed resonant lowpass."""

from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np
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
        total_seg = a_len + d_len + r_len
        if total_seg > n and total_seg > 0:
            scale = n / total_seg
            a_len = max(1, int(a_len * scale))
            d_len = max(1, int(d_len * scale))
            r_len = max(1, int(r_len * scale))
            while a_len + d_len + r_len > n and d_len > 1:
                d_len -= 1
            while a_len + d_len + r_len > n and r_len > 1:
                r_len -= 1
        body = max(0, n - a_len - d_len - r_len)
        if body < int(0.03 * rate):
            body = max(0, n - a_len - r_len)
            d_len = max(0, min(d_len, n - a_len - r_len))

    parts: list[np.ndarray] = []
    attack_seg = _exp_env_segment(a_len, 0.0, 1.0, max(attack * 0.25, 0.002), rate)
    parts.append(attack_seg)
    attack_peak = float(attack_seg[-1])
    if d_len > 0:
        decay_seg = _exp_env_segment(
            d_len, attack_peak, sustain_level, max(decay * 0.2, 0.004), rate
        )
        parts.append(decay_seg)
    if body > 0:
        sustain_start = float(parts[-1][-1]) if parts else sustain_level
        if abs(sustain_start - sustain_level) > 1e-4:
            bridge = max(1, min(body, int(0.002 * rate)))
            parts.append(
                _exp_env_segment(bridge, sustain_start, sustain_level, 0.0015, rate)
            )
            body = max(0, body - bridge)
        if body > 0:
            parts.append(np.full(body, sustain_level, dtype=np.float32))
    release_start = float(parts[-1][-1]) if parts else sustain_level
    parts.append(_exp_env_segment(r_len, release_start, 0.0, max(release * 0.35, 0.006), rate))

    env = np.concatenate(parts)
    if len(env) < n:
        env = np.pad(env, (0, n - len(env)))
    return env[:n]


def bandlimited_wave(
    phase: np.ndarray,
    morph: float,
    f0: float,
    rate: int,
    *,
    enable_os: bool | None = None,
) -> np.ndarray:
    """Sine (0) → saw (0.5) → square (1) via additive series capped below Nyquist."""
    del enable_os  # legacy measurement hook (no alternate path)
    morph = max(0.0, min(1.0, morph))
    out = np.sin(phase).astype(np.float64)
    nyq = rate * 0.5
    max_h = max(1, int(nyq / max(f0, 20.0)) - 1)
    max_h = min(max_h, 96)
    if morph <= 0.05:
        return out.astype(np.float32)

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
    peak = np.max(np.abs(mixed)) + 1e-9
    return (mixed / peak).astype(np.float32)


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


@dataclass
class BiquadDf2tState:
    """DF2T biquad delays (persists across host blocks)."""

    z1: float = 0.0
    z2: float = 0.0

    def copy(self) -> BiquadDf2tState:
        return BiquadDf2tState(self.z1, self.z2)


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
    filter_state: BiquadDf2tState | None = None,
    smooth_coefficients: bool = True,
) -> tuple[np.ndarray, BiquadDf2tState]:
    """Per-sample RBJ lowpass (DF2T); filter state carries across coefficient updates."""
    del smooth_coefficients  # reserved for measurement baseline toggles (no-op in production)
    n = len(samples)
    x = samples.astype(np.float64)
    ctrl = _cutoff_control_series(cutoff_norm_series, rate, smooth_cutoff=smooth_cutoff)
    st = filter_state.copy() if filter_state is not None else BiquadDf2tState()
    z1 = st.z1
    z2 = st.z2
    out = np.empty(n, dtype=np.float64)
    for i in range(n):
        fc = map_filter_cutoff_hz(float(ctrl[i]))
        b0, b1, b2, a1, a2 = _biquad_coeffs(rate, fc, resonance)
        xi = x[i]
        yi = b0 * xi + z1
        z1 = b1 * xi - a1 * yi + z2
        z2 = b2 * xi - a2 * yi
        out[i] = yi
    st.z1 = z1
    st.z2 = z2
    return out.astype(np.float32), st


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


@dataclass
class PreviewStreamState:
    """Carries integrator state across host audio blocks."""

    filter: BiquadDf2tState
    global_sample: int = 0

    def copy(self) -> PreviewStreamState:
        return PreviewStreamState(self.filter.copy(), self.global_sample)


def _cutoff_series_with_events(
    n: int,
    rate: int,
    base_cutoff: float,
    events: list[tuple[int, float]],
) -> np.ndarray:
    """Piecewise-constant cutoff automation (sample index, norm value)."""
    ctrl = np.full(n, base_cutoff, dtype=np.float64)
    for idx, val in sorted(events, key=lambda x: x[0]):
        if 0 <= idx < n:
            ctrl[idx:] = val
    return ctrl


def _osc_mix_segment(
    params: SynthParameters,
    start: int,
    length: int,
    rate: int,
    fundamental_hz: float,
    *,
    osc_oversample: bool | None = None,
) -> np.ndarray:
    if length <= 0:
        return np.array([], dtype=np.float32)
    t = (np.arange(start, start + length, dtype=np.float64)) / rate
    f0 = fundamental_hz
    phase = 2.0 * math.pi * f0 * t
    phase2 = 2.0 * math.pi * f0 * (1.0 + params.detune * 0.06) * t
    osc1 = bandlimited_wave(phase, params.osc1_wave, f0, rate, enable_os=osc_oversample)
    osc2 = bandlimited_wave(
        phase2, min(1.0, params.osc2_wave * 1.1), f0, rate, enable_os=osc_oversample
    )
    mix = (osc1 + osc2 * params.osc2_wave) * 0.5
    cat = params.category.lower()
    if any(k in cat for k in ("808", "sub", "trap_808")):
        sub = np.sin(phase * 0.5).astype(np.float32)
        mix = mix * 0.55 + sub * 0.45
    return mix.astype(np.float32)


def synthesize_preview_host_blocks(
    params: SynthParameters,
    *,
    duration: float,
    rate: int,
    fundamental_hz: float,
    block_size: int = 512,
    cutoff_events: list[tuple[int, float]],
    base_cutoff: float | None = None,
    smooth_filter: bool = True,
    onset_declick: bool = True,
    stream_state: PreviewStreamState | None = None,
    reset_filter_each_block: bool = False,
) -> tuple[np.ndarray, PreviewStreamState]:
    """Render with 512-style blocks and persistent filter state (split CC / MIDI tests)."""
    n_total = int(rate * duration)
    base = params.filter_cutoff if base_cutoff is None else base_cutoff
    cutoff_series = _cutoff_series_with_events(n_total, rate, base, cutoff_events)
    st = stream_state.copy() if stream_state is not None else PreviewStreamState(BiquadDf2tState())
    env_full = adsr_envelope(
        n_total,
        rate,
        params.amp_attack,
        params.amp_decay,
        params.amp_sustain,
        params.amp_release,
    )
    if onset_declick:
        env_full *= _onset_declick_env(n_total, rate)
    env_full *= params.master_volume

    chunks: list[np.ndarray] = []
    pos = 0
    while pos < n_total:
        blen = min(block_size, n_total - pos)
        mix = _osc_mix_segment(params, pos, blen, rate, fundamental_hz)
        mix *= env_full[pos : pos + blen]
        seg_ctrl = cutoff_series[pos : pos + blen]
        filt_state = BiquadDf2tState() if reset_filter_each_block else st.filter
        mix, filt_state = _lowpass_time_varying(
            mix,
            rate,
            seg_ctrl,
            params.filter_resonance,
            smooth_cutoff=smooth_filter,
            filter_state=filt_state,
        )
        if not reset_filter_each_block:
            st.filter = filt_state
        chunks.append(mix)
        pos += blen
        st.global_sample = pos
    out = np.concatenate(chunks) if chunks else np.array([], dtype=np.float32)
    peak = float(np.max(np.abs(out))) if out.size else 0.0
    ceiling = 0.84
    if peak > ceiling:
        out = (out * (ceiling / peak)).astype(np.float32)
    return out, st


def max_automation_boundary_spike(samples: np.ndarray, event_indices: list[int]) -> float:
    """Largest |Δsample| at automation boundaries vs median |Δ| (host split stress)."""
    if len(samples) < 4:
        return 0.0
    d = np.abs(np.diff(samples.astype(np.float64)))
    med = float(np.median(d)) + 1e-12
    spikes = [float(d[i]) for i in event_indices if 0 < i < len(d)]
    if not spikes:
        return 0.0
    return float(max(spikes) / med)


def synthesize_preview(
    params: SynthParameters,
    duration: float = 1.2,
    rate: int = 44100,
    *,
    fundamental_hz: float,
    smooth_filter: bool = True,
    smooth_coefficients: bool = True,
    osc_oversample: bool | None = None,
    onset_declick: bool = True,
) -> np.ndarray:
    n = int(rate * duration)
    t = np.arange(n, dtype=np.float64) / rate
    f0 = fundamental_hz
    phase = 2.0 * math.pi * f0 * t
    phase2 = 2.0 * math.pi * f0 * (1.0 + params.detune * 0.06) * t
    osc1 = bandlimited_wave(phase, params.osc1_wave, f0, rate, enable_os=osc_oversample)
    osc2 = bandlimited_wave(
        phase2, min(1.0, params.osc2_wave * 1.1), f0, rate, enable_os=osc_oversample
    )
    mix = (osc1 + osc2 * params.osc2_wave) * 0.5
    cat = params.category.lower()
    if any(k in cat for k in ("808", "sub", "trap_808")):
        sub = np.sin(phase * 0.5).astype(np.float32)
        mix = mix * 0.55 + sub * 0.45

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
    mix, _ = _lowpass_time_varying(
        mix,
        rate,
        cutoff_series,
        params.filter_resonance,
        smooth_cutoff=smooth_filter,
        smooth_coefficients=smooth_coefficients,
    )

    peak = float(np.max(np.abs(mix)))
    ceiling = 0.84
    if peak > ceiling:
        mix = mix * (ceiling / peak)
    return mix.astype(np.float32)

