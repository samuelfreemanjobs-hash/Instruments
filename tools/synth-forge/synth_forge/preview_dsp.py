"""Offline preview DSP: band-limited oscs, ADSR, resonant lowpass."""

from __future__ import annotations

import math

import numpy as np
from scipy.signal import lfilter

from synth_forge.models import SynthParameters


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


def bandlimited_wave(phase: np.ndarray, morph: float, f0: float, rate: int) -> np.ndarray:
    """Sine (0) → saw (0.5) → square (1) via additive series capped below Nyquist."""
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


def _biquad_lowpass(samples: np.ndarray, rate: int, cutoff_hz: float, resonance: float) -> np.ndarray:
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
    b0, b1, b2 = b0 / a0, b1 / a0, b2 / a0
    a1, a2 = a1 / a0, a2 / a0

    b = np.array([b0, b1, b2], dtype=np.float64)
    a = np.array([1.0, a1, a2], dtype=np.float64)
    y = lfilter(b, a, samples.astype(np.float64))
    return y.astype(np.float32)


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
) -> np.ndarray:
    n = int(rate * duration)
    t = np.arange(n, dtype=np.float64) / rate
    f0 = fundamental_hz
    phase = 2.0 * math.pi * f0 * t
    phase2 = 2.0 * math.pi * f0 * (1.0 + params.detune * 0.06) * t
    osc1 = bandlimited_wave(phase, params.osc1_wave, f0, rate)
    osc2 = bandlimited_wave(phase2, min(1.0, params.osc2_wave * 1.1), f0, rate)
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

    cutoff_hz = map_filter_cutoff_hz(params.filter_cutoff)
    mix = _biquad_lowpass(mix, rate, cutoff_hz, params.filter_resonance)

    peak = float(np.max(np.abs(mix)))
    ceiling = 0.84
    if peak > ceiling:
        mix = mix * (ceiling / peak)
    return mix.astype(np.float32)