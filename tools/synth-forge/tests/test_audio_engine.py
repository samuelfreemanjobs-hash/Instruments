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


def test_adsr_attack_decay_join_is_continuous():
    from synth_forge.preview_dsp import adsr_envelope

    p = SynthParameters(
        category="fm_pluck",
        amp_attack=0.008,
        amp_decay=0.4,
        amp_sustain=0.08,
        amp_release=0.25,
    )
    rate = 44100
    env = adsr_envelope(int(1.2 * rate), rate, p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release)
    assert float(np.max(np.abs(np.diff(env)))) < 0.05


def test_host_blocks_carry_filter_state():
    from synth_forge.preview_dsp import synthesize_preview_host_blocks

    params = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.7,
        master_volume=0.8,
        filter_cutoff=0.32,
        filter_resonance=0.55,
        lfo_rate=0.0,
        lfo_depth=0.0,
        amp_attack=0.05,
        amp_sustain=0.85,
    )
    rate = 44100
    events = [(64, 0.65), (300, 0.25)]
    cont, _ = synthesize_preview_host_blocks(
        params,
        duration=0.9,
        rate=rate,
        fundamental_hz=82.0,
        block_size=512,
        cutoff_events=events,
    )
    assert len(cont) == int(0.9 * rate)
    assert np.isfinite(cont).all()
    assert float(np.max(np.abs(cont))) > 0.01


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
