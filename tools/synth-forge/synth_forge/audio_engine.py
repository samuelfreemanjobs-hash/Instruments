from __future__ import annotations

import math
import wave
from pathlib import Path

import numpy as np
from scipy.fft import rfft

from synth_forge.models import SynthParameters
from synth_forge.preview_dsp import map_filter_cutoff_hz, synthesize_preview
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


def _synthesize(
    params: SynthParameters,
    duration: float = 1.2,
    rate: int = 44100,
    *,
    smooth_filter: bool = True,
    smooth_coefficients: bool = True,
    osc_oversample: bool | None = None,
    onset_declick: bool = True,
) -> np.ndarray:
    return synthesize_preview(
        params,
        duration=duration,
        rate=rate,
        fundamental_hz=_fundamental_hz(params),
        smooth_filter=smooth_filter,
        smooth_coefficients=smooth_coefficients,
        osc_oversample=osc_oversample,
        onset_declick=onset_declick,
    )


def render_samples(
    params: SynthParameters,
    duration: float = 1.2,
    rate: int = 44100,
    *,
    smooth_filter: bool = True,
    smooth_coefficients: bool = True,
    osc_oversample: bool | None = None,
    onset_declick: bool = True,
) -> np.ndarray:
    return _synthesize(
        params,
        duration=duration,
        rate=rate,
        smooth_filter=smooth_filter,
        smooth_coefficients=smooth_coefficients,
        osc_oversample=osc_oversample,
        onset_declick=onset_declick,
    )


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


def preview_filter_centroid_sweep(params: SynthParameters, rate: int = 44100) -> dict[str, float]:
    """Diagnostic: centroid at low vs high cutoff (proves filter is active)."""
    low = params.model_copy(update={"filter_cutoff": 0.05})
    high = params.model_copy(update={"filter_cutoff": 0.95})
    c_lo = measure_audio(render_samples(low, rate=rate), rate=rate, clamp_peak=False)[
        "spectral_centroid_hz"
    ]
    c_hi = measure_audio(render_samples(high, rate=rate), rate=rate, clamp_peak=False)[
        "spectral_centroid_hz"
    ]
    return {
        "centroid_hz_cutoff_low": c_lo,
        "centroid_hz_cutoff_high": c_hi,
        "centroid_delta_hz": c_hi - c_lo,
        "cutoff_hz_mapped_low": map_filter_cutoff_hz(0.05),
        "cutoff_hz_mapped_high": map_filter_cutoff_hz(0.95),
    }