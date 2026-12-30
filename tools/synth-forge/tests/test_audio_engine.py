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


def test_lfo_depth_modulates_preview_spectrum():
    from synth_forge.preview_dsp import _lfo_hz

    base = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.7,
        master_volume=0.8,
        filter_cutoff=0.4,
        lfo_rate=0.7,
        lfo_depth=0.0,
    )
    modulated = base.model_copy(update={"lfo_depth": 0.85})
    a = render_samples(base, duration=1.5)
    b = render_samples(modulated, duration=1.5)
    from synth_forge.audio_engine import measure_audio

    hz = _lfo_hz(base.lfo_rate)
    assert hz > 2.0
    m_a = measure_audio(a, clamp_peak=False)
    m_b = measure_audio(b, clamp_peak=False)
    assert abs(m_a["spectral_centroid_hz"] - m_b["spectral_centroid_hz"]) > 40.0


def test_smoothing_reduces_lfo_cutoff_control_steps():
    from synth_forge.preview_dsp import _lfo_hz, _modulated_cutoff_series, max_cutoff_control_step_hz

    rate = 44100
    duration = 2.0
    params = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.72,
        master_volume=0.82,
        filter_cutoff=0.42,
        filter_resonance=0.5,
        lfo_rate=0.62,
        lfo_depth=0.88,
    )
    n = int(rate * duration)
    t = np.arange(n, dtype=np.float64) / rate
    ctrl = _modulated_cutoff_series(
        n, rate, params.filter_cutoff, params.lfo_rate, params.lfo_depth, t
    )
    jump_raw = max_cutoff_control_step_hz(ctrl, rate, smooth_cutoff=False)
    jump_smooth = max_cutoff_control_step_hz(ctrl, rate, smooth_cutoff=True)
    assert _lfo_hz(params.lfo_rate) > 0.5
    assert jump_smooth < jump_raw * 0.75
    assert jump_raw > 30.0


def test_fast_lfo_modulation_output_is_finite_and_stable():
    probe = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.72,
        master_volume=0.82,
        filter_cutoff=0.42,
        filter_resonance=0.55,
        lfo_rate=0.88,
        lfo_depth=0.95,
        amp_attack=0.02,
    )
    s = render_samples(probe, duration=1.5, smooth_filter=True)
    assert np.isfinite(s).all()
    d = np.abs(np.diff(s.astype(np.float64)))
    assert float(np.percentile(d, 99.9)) < 0.4


def test_onset_declick_reduces_fast_attack_click():
    probe = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.72,
        master_volume=0.82,
        filter_cutoff=0.42,
        lfo_rate=0.62,
        lfo_depth=0.88,
        amp_attack=0.01,
        amp_sustain=0.2,
        amp_release=0.05,
    )
    raw = render_samples(probe, duration=0.35, smooth_filter=True, onset_declick=False)
    declicked = render_samples(probe, duration=0.35, smooth_filter=True, onset_declick=True)
    rate = 44100
    click_len = max(64, int(0.004 * rate))
    raw_rms = float(np.sqrt(np.mean(raw[:click_len] ** 2)) + 1e-12)
    dec_rms = float(np.sqrt(np.mean(declicked[:click_len] ** 2)) + 1e-12)
    assert dec_rms < raw_rms * 0.9


def test_pitch_glide_moves_808_early_pitch():
    from synth_forge.preview_dsp import _pitch_ratio_series, pitch_glide_probe_metrics

    rate = 44100
    f0 = 55.0
    n = int(rate * 0.85)
    flat = SynthParameters(
        category="sub_808",
        pitch_glide=0.48,
        amp_attack=0.01,
        filter_cutoff=0.25,
        master_volume=0.85,
        lfo_depth=0.0,
    )
    ignored = render_samples(flat, duration=0.85, apply_pitch_glide=False)
    active = render_samples(flat, duration=0.85, apply_pitch_glide=True)
    ratio = _pitch_ratio_series(n, rate, flat.pitch_glide, flat.category)
    span = pitch_glide_probe_metrics(f0 * ratio, rate)["pitch_glide_span_hz"]
    assert span > 6.0
    from synth_forge.audio_engine import measure_audio

    m0 = measure_audio(ignored[: n // 2], rate=rate, clamp_peak=False)
    m1 = measure_audio(active[: n // 2], rate=rate, clamp_peak=False)
    assert abs(m0["spectral_centroid_hz"] - m1["spectral_centroid_hz"]) > 6.0


def test_glide_portamento_no_splice_amplitude_dip():
    from synth_forge.glide_onset_metrics import glide_splice_neighbor_rms_ratio
    from synth_forge.preview_dsp import synthesize_preview

    rate = 44100
    params = SynthParameters(
        category="sub_808",
        pitch_glide=0.62,
        osc1_wave=0.92,
        amp_attack=0.003,
        amp_sustain=0.9,
        filter_cutoff=0.9,
        master_volume=0.84,
        lfo_depth=0.0,
        lfo_rate=0.0,
    )
    for f0 in (55.0, 280.0):
        samples = synthesize_preview(
            params, 0.25, rate, fundamental_hz=f0, apply_pitch_glide=True
        )
        ratio = glide_splice_neighbor_rms_ratio(samples, rate, center_ms=50.0)
        assert ratio >= 0.55, f"splice dip at f0={f0}: neighbor ratio {ratio}"


def test_high_pitch_glide_lookahead_reduces_onset_fold():
    from synth_forge.glide_onset_metrics import (
        glide_onset_fold_db,
        instantaneous_hz_series,
        render_with_legacy_percentile_bl,
    )
    from synth_forge.preview_dsp import synthesize_preview

    rate = 44100
    params = SynthParameters(
        category="sub_808",
        pitch_glide=0.62,
        osc1_wave=0.92,
        amp_attack=0.003,
        filter_cutoff=0.92,
        master_volume=0.84,
        lfo_depth=0.0,
        lfo_rate=0.0,
    )
    f0 = 280.0
    duration = 1.0
    n = int(rate * duration)
    inst_series = instantaneous_hz_series(params, n, rate, fundamental_hz=f0)
    inst0 = float(inst_series[0])
    legacy = render_with_legacy_percentile_bl(params, duration, rate, f0)
    fixed = synthesize_preview(
        params, duration, rate, fundamental_hz=f0, apply_pitch_glide=True
    )
    fold_legacy = glide_onset_fold_db(
        legacy, rate, inst_hz_start=inst0, inst_hz_series=inst_series, window_ms=35
    )
    fold_fixed = glide_onset_fold_db(
        fixed, rate, inst_hz_start=inst0, inst_hz_series=inst_series, window_ms=35
    )
    assert fold_fixed < fold_legacy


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
