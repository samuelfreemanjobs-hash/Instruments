#!/usr/bin/env python3
"""Measure LFO filter modulation + smoothing: zipper sidebands, onset click, CPU."""

from __future__ import annotations

import argparse
import json
import math
import sys
import time
from pathlib import Path

import numpy as np
from scipy.fft import rfft

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from synth_forge.audio_engine import render_samples, write_evidence_wav  # noqa: E402
from synth_forge.models import SynthParameters  # noqa: E402
from synth_forge.underground_bank import DEFAULT_BANK_PATH, load_bank, presets_from_document  # noqa: E402


def _modulation_sideband_db(samples: np.ndarray, rate: int, lfo_hz: float, f0: float = 82.0) -> float:
    """HF energy not explained by f0 harmonics or LFO sidebands — proxy for cutoff zipper."""
    spec = np.abs(rfft(samples))
    freqs = np.fft.rfftfreq(len(samples), 1 / rate)
    nyq = rate / 2
    harm_mask = np.zeros_like(freqs, dtype=bool)
    for h in range(1, 120):
        hf = f0 * h
        if hf >= nyq - 40:
            break
        harm_mask |= np.abs(freqs - hf) < (18 + h)
    for k in range(-4, 5):
        lf = abs(k) * lfo_hz
        if lf < 15 or lf > nyq - 50:
            continue
        for h in range(1, 40):
            carrier = f0 * h
            if carrier >= nyq - 40:
                break
            harm_mask |= np.abs(freqs - (carrier + lf)) < 28
            harm_mask |= np.abs(freqs - abs(carrier - lf)) < 28
    zipper_band = (freqs > 2500) & (freqs < nyq - 120) & (~harm_mask)
    total_e = float(np.sum(spec**2) + 1e-12)
    zip_e = float(np.sum(spec[zipper_band] ** 2))
    return 10 * math.log10(zip_e / total_e)


def _onset_click_db(samples: np.ndarray, rate: int) -> float:
    click_len = max(64, int(0.004 * rate))
    body_start = int(0.08 * rate)
    body_len = min(int(0.12 * rate), len(samples) - body_start)
    if body_len < 32:
        return 0.0
    click_rms = float(np.sqrt(np.mean(samples[:click_len] ** 2)) + 1e-12)
    body_rms = float(np.sqrt(np.mean(samples[body_start : body_start + body_len] ** 2)) + 1e-12)
    return 20 * math.log10(click_rms / body_rms)


def _bench(
    params: SynthParameters,
    *,
    smooth_filter: bool,
    onset_declick: bool = True,
    iterations: int = 80,
) -> dict[str, float]:
    t0 = time.perf_counter()
    for _ in range(iterations):
        render_samples(
            params,
            duration=1.2,
            smooth_filter=smooth_filter,
            onset_declick=onset_declick,
        )
    elapsed = time.perf_counter() - t0
    return {
        "ms_per_render": round(elapsed / iterations * 1000, 3),
        "renders_per_sec": round(iterations / elapsed, 1),
    }


def _lfo_probe_params() -> SynthParameters:
    return SynthParameters(
        category="phonk_reese",
        osc1_wave=0.72,
        osc2_wave=0.55,
        master_volume=0.82,
        filter_cutoff=0.42,
        filter_resonance=0.55,
        amp_attack=0.01,
        amp_decay=0.35,
        amp_sustain=0.78,
        amp_release=0.4,
        lfo_rate=0.62,
        lfo_depth=0.88,
        detune=0.14,
    )


def build_comparison() -> dict[str, object]:
    from synth_forge.preview_dsp import (
        _lfo_hz,
        _modulated_cutoff_series,
        max_cutoff_control_step_hz,
        max_pseudo_block_output_spike,
    )

    probe = _lfo_probe_params()
    sr = 44100
    lfo_hz = _lfo_hz(probe.lfo_rate)
    dur = 2.0
    t = np.arange(int(sr * dur), dtype=np.float64) / sr
    ctrl = _modulated_cutoff_series(
        len(t), sr, probe.filter_cutoff, probe.lfo_rate, probe.lfo_depth, t
    )
    # Before path: no cutoff smooth, no onset de-click (#203-style transient baseline).
    raw = render_samples(probe, duration=dur, rate=sr, smooth_filter=False, onset_declick=False)
    # After path: smoothed cutoff control + onset de-click (#221 production defaults).
    smooth = render_samples(probe, duration=dur, rate=sr, smooth_filter=True, onset_declick=True)
    return {
        "lfo_hz": round(lfo_hz, 3),
        "max_cutoff_control_step_hz_unsmoothed": round(
            max_cutoff_control_step_hz(ctrl, sr, smooth_cutoff=False), 1
        ),
        "max_cutoff_control_step_hz_smoothed": round(
            max_cutoff_control_step_hz(ctrl, sr, smooth_cutoff=True), 1
        ),
        "pseudo_block_output_spike_ratio_unsmoothed": round(
            max_pseudo_block_output_spike(raw), 3
        ),
        "pseudo_block_output_spike_ratio_smoothed": round(
            max_pseudo_block_output_spike(smooth), 3
        ),
        "zipper_sideband_db_unsmoothed": round(_modulation_sideband_db(raw, sr, lfo_hz), 2),
        "zipper_sideband_db_smoothed": round(_modulation_sideband_db(smooth, sr, lfo_hz), 2),
        "onset_click_db_before_no_declick": round(_onset_click_db(raw, sr), 2),
        "onset_click_db_after_declick": round(_onset_click_db(smooth, sr), 2),
        "cpu_unsmoothed_lfo": _bench(probe, smooth_filter=False, onset_declick=False, iterations=40),
        "cpu_smoothed_lfo": _bench(probe, smooth_filter=True, onset_declick=True, iterations=40),
        "cpu_typical_phonk_cowbell": _bench(
            SynthParameters(
                category="phonk_cowbell",
                osc1_wave=0.95,
                master_volume=0.85,
                lfo_rate=0.18,
                lfo_depth=0.15,
            ),
            smooth_filter=True,
            onset_declick=True,
            iterations=80,
        ),
    }


def _bank_gate() -> dict[str, object]:
    if not DEFAULT_BANK_PATH.is_file():
        return {"skipped": True}
    from synth_forge.bank_quality import audit_preview_metrics

    presets = presets_from_document(load_bank(DEFAULT_BANK_PATH))
    return audit_preview_metrics(presets)


def _write_plots(out_dir: Path) -> list[str]:
    import matplotlib.pyplot as plt

    from synth_forge.preview_dsp import _lfo_hz

    out_dir.mkdir(parents=True, exist_ok=True)
    probe = _lfo_probe_params()
    sr = 44100
    lfo_hz = _lfo_hz(probe.lfo_rate)
    before = render_samples(probe, duration=1.0, rate=sr, smooth_filter=False, onset_declick=False)
    after = render_samples(probe, duration=1.0, rate=sr, smooth_filter=True, onset_declick=True)

    fig, ax = plt.subplots(figsize=(9, 5.0))
    spec_before = 20 * np.log10(np.abs(rfft(before)) + 1e-9)
    spec_after = 20 * np.log10(np.abs(rfft(after)) + 1e-9)
    freqs = np.fft.rfftfreq(len(before), 1 / sr)
    peak = max(float(np.max(spec_before)), float(np.max(spec_after)))
    ax.plot(
        freqs,
        spec_before,
        label="Before: quantized cutoff, no onset de-click",
        color="#ea580c",
        linewidth=1.1,
        linestyle="-",
    )
    ax.plot(
        freqs,
        spec_after,
        label="After: smoothed DF2T lowpass + onset de-click",
        color="#0284c7",
        linewidth=1.1,
        linestyle="--",
    )
    ax.set_xlim(0, 14000)
    ax.set_ylim(peak - 85, peak + 3)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.set_title(f"Phonk reese LFO ({lfo_hz:.2f} Hz) — spectrum")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.12), ncol=1, fontsize=9)
    path = out_dir / "lfo_zipper_spectrum.png"
    fig.tight_layout()
    fig.savefig(path, dpi=150, bbox_inches="tight")
    plt.close(fig)

    fig2, (ax_a, ax_b) = plt.subplots(2, 1, figsize=(9, 4.8), sharex=True)
    click_n = int(0.012 * sr)
    t_ms = np.arange(click_n) / sr * 1000
    ax_a.plot(t_ms, before[:click_n], color="#ea580c", linewidth=1.0)
    ax_a.set_ylabel("Amplitude")
    ax_a.set_title("Before — note-on (fast attack, no de-click ramp)")
    ax_a.grid(True, alpha=0.25)
    ax_b.plot(t_ms, after[:click_n], color="#0284c7", linewidth=1.0)
    ax_b.set_xlabel("Time (ms)")
    ax_b.set_ylabel("Amplitude")
    ax_b.set_title("After — onset de-click + smoothed modulated filter")
    ax_b.grid(True, alpha=0.25)
    path2 = out_dir / "onset_declick_waveform.png"
    fig2.tight_layout()
    fig2.savefig(path2, dpi=150)
    plt.close(fig2)
    return [path.name, path2.name]


def render_demo_wavs(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    doc = load_bank(DEFAULT_BANK_PATH)
    presets = presets_from_document(doc)
    for cat in ("phonk_reese", "dark_trap_pad", "phonk_cowbell"):
        preset = next(p for p in presets if p.parameters.category == cat)
        write_evidence_wav(preset.parameters, out_dir / f"demo_{cat}_lfo.wav")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--json-out", type=Path, required=True)
    parser.add_argument("--phase", default="after_lfo_smooth_elite")
    parser.add_argument("--plots-dir", type=Path, default=None)
    parser.add_argument("--wav-dir", type=Path, default=None)
    args = parser.parse_args()
    cmp = build_comparison()
    metrics: dict[str, object] = {
        "phase": args.phase,
        "weakness": "LFO filter zipper + onsets; audit: per-sample DF2T filter + isolated onset_declick in metrics.",
        "modulation_probe": cmp,
        "bank_preview_gate": _bank_gate(),
    }
    if args.phase.startswith("after"):
        metrics["improvement"] = {
            "control_step_reduction_hz": round(
                cmp["max_cutoff_control_step_hz_unsmoothed"]
                - cmp["max_cutoff_control_step_hz_smoothed"],
                1,
            ),
            "pseudo_block_spike_ratio_reduction": round(
                cmp["pseudo_block_output_spike_ratio_unsmoothed"]
                - cmp["pseudo_block_output_spike_ratio_smoothed"],
                3,
            ),
            "zipper_sideband_reduction_db": round(
                cmp["zipper_sideband_db_unsmoothed"] - cmp["zipper_sideband_db_smoothed"], 2
            ),
            "onset_click_reduction_db": round(
                cmp["onset_click_db_before_no_declick"] - cmp["onset_click_db_after_declick"], 2
            ),
        }
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.plots_dir:
        metrics["plots"] = _write_plots(args.plots_dir)
        args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.wav_dir:
        render_demo_wavs(args.wav_dir)


if __name__ == "__main__":
    main()