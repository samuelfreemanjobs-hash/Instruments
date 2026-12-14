from __future__ import annotations

import math
import wave
from pathlib import Path

import numpy as np
from scipy.fft import rfft

from synth_forge.models import SynthParameters
from synth_forge.safety import MAX_EVIDENCE_PEAK_DBFS, clamp_preview_peak_dbfs

PREVIEW_DIR = Path(__file__).resolve().parent / "previews"
PREVIEW_DIR.mkdir(exist_ok=True)


def _fundamental_hz(params: SynthParameters) -> float:
    cat = params.category.lower()
    if any(k in cat for k in ("808", "sub", "trap_808", "xd_trap")):
        return 55.0
    if "cowbell" in cat or "memphis_lead" in cat:
        return 880.0
    if "pad" in cat:
        return 130.0
    if "pluck" in cat or "fm_pluck" in cat:
        return 440.0
    if "phonk_reese" in cat or "reese" in cat:
        return 82.0
    return 220.0


def _synthesize(params: SynthParameters, duration: float = 1.2, rate: int = 44100) -> np.ndarray:
    t = np.linspace(0, duration, int(rate * duration), endpoint=False)
    f0 = _fundamental_hz(params)
    phase = 2 * np.pi * f0 * t
    osc1 = np.sin(phase)
    if params.osc1_wave > 0.5:
        osc1 = np.sign(np.sin(phase)) * 0.7 + osc1 * 0.3
    osc2 = np.sin(phase * (1 + params.detune * 0.05))
    mix = (osc1 + osc2 * params.osc2_wave) * 0.5
    attack = max(0.001, params.amp_attack * 0.5)
    release = max(0.001, params.amp_release * 0.8)
    env = np.ones_like(mix)
    n = len(env)
    a_s = min(int(attack * rate), n)
    r_s = min(int(release * rate), n)
    sustain_end = min(max(a_s, n - r_s), n)
    if a_s > 0:
        env[:a_s] = np.linspace(0, 1, a_s)
    release_len = n - sustain_end
    if release_len > 0:
        env[sustain_end:] = np.linspace(1, 0, release_len)
    mix *= env * params.master_volume
    cutoff = 0.2 + params.filter_cutoff * 0.75
    mix = mix * (0.5 + cutoff * 0.5)
    return mix.astype(np.float32)


def render_samples(
    params: SynthParameters, duration: float = 1.2, rate: int = 44100
) -> np.ndarray:
    return _synthesize(params, duration=duration, rate=rate)


def measure_audio(
    samples: np.ndarray, rate: int = 44100, *, clamp_peak: bool = True
) -> dict[str, float]:
    mono = samples if samples.ndim == 1 else samples.mean(axis=1)
    peak = float(np.max(np.abs(mono)))
    rms = float(np.sqrt(np.mean(mono**2)))
    peak_db = 20 * math.log10(max(peak, 1e-9))
    rms_db = 20 * math.log10(max(rms, 1e-9))
    spectrum = np.abs(rfft(mono))
    freqs = np.fft.rfftfreq(len(mono), 1 / rate)
    mag = spectrum / (np.sum(spectrum) + 1e-12)
    centroid = float(np.sum(freqs * mag))
    flatness = float(np.exp(np.mean(np.log(spectrum + 1e-12))) / (np.mean(spectrum) + 1e-12))
    phase_corr = 1.0
    reported_peak = clamp_preview_peak_dbfs(peak_db) if clamp_peak else float(peak_db)
    return {
        "peak_dbfs": reported_peak,
        "rms_dbfs": rms_db,
        "spectral_centroid_hz": centroid,
        "spectral_flatness": flatness,
        "stereo_phase_correlation": phase_corr,
    }


def _scale_to_peak_dbfs(samples: np.ndarray, max_dbfs: float) -> np.ndarray:
    peak = float(np.max(np.abs(samples)))
    target = 10 ** (max_dbfs / 20)
    if peak > target > 0:
        return (samples * (target / peak)).astype(np.float32)
    return samples


def write_preview_wav(params: SynthParameters, preset_id: str) -> tuple[Path, dict[str, float]]:
    samples = _scale_to_peak_dbfs(_synthesize(params), -12.0)
    metrics = measure_audio(samples)
    path = PREVIEW_DIR / f"{preset_id}.wav"
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(44100)
        ints = (samples * 32767).astype(np.int16)
        wf.writeframes(ints.tobytes())
    return path, metrics


def write_evidence_wav(
    params: SynthParameters, dest: Path, duration: float = 1.0, rate: int = 44100
) -> dict[str, float]:
    """Render offline preview for CI evidence (peak <= -0.5 dBFS)."""
    samples = _scale_to_peak_dbfs(
        _synthesize(params, duration=duration, rate=rate), MAX_EVIDENCE_PEAK_DBFS
    )
    metrics = measure_audio(samples, rate=rate, clamp_peak=False)
    dest.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(dest), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(rate)
        ints = (samples * 32767).astype(np.int16)
        wf.writeframes(ints.tobytes())
    return metrics