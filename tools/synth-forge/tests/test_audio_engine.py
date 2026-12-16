from synth_forge.audio_engine import measure_audio, render_samples, write_preview_wav
from synth_forge.models import SynthParameters
from synth_forge.safety import MAX_PREVIEW_PEAK_DBFS
import numpy as np


def test_preview_respects_peak_limit(tmp_path, monkeypatch):
    import synth_forge.audio_engine as ae

    monkeypatch.setattr(ae, "PREVIEW_DIR", tmp_path)
    path, metrics = write_preview_wav(SynthParameters(master_volume=0.99), "peak-test")
    assert path.exists()
    assert metrics["peak_dbfs"] <= MAX_PREVIEW_PEAK_DBFS


def test_measure_audio_metrics():
    samples = np.sin(np.linspace(0, 1, 1000)).astype(np.float32) * 0.1
    m = measure_audio(samples)
    assert "spectral_centroid_hz" in m
    assert m["peak_dbfs"] < 0


def test_preview_filter_cutoff_moves_spectrum():
    from synth_forge.audio_engine import preview_filter_centroid_sweep

    base = SynthParameters(category="phonk_cowbell", osc1_wave=0.9, master_volume=0.8)
    sweep = preview_filter_centroid_sweep(base)
    assert sweep["centroid_delta_hz"] > 800.0


def test_phonk_cowbell_alias_energy_bounded():
    from scipy.fft import rfft

    rate = 44100
    params = SynthParameters(category="phonk_cowbell", osc1_wave=0.98, master_volume=0.8)
    samples = render_samples(params, duration=2.0, rate=rate)
    spec = np.abs(rfft(samples))
    freqs = np.fft.rfftfreq(len(samples), 1 / rate)
    f0 = 880.0
    nyq = rate / 2
    harm_mask = np.zeros_like(freqs, dtype=bool)
    for h in range(1, 80):
        hf = f0 * h
        if hf >= nyq - 50:
            break
        harm_mask |= np.abs(freqs - hf) < (25 + h * 2)
    alias_band = (freqs > 6000) & (freqs < nyq - 100) & (~harm_mask)
    total_e = float(np.sum(spec**2) + 1e-12)
    alias_e = float(np.sum(spec[alias_band]**2))
    alias_db = 10 * np.log10(alias_e / total_e)
    assert alias_db < -28.0
