#!/usr/bin/env python3
"""Measure pitch-glide onset aliasing vs legacy cap and oversampled reference."""

from __future__ import annotations

import argparse
import json
import statistics
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from synth_forge.audio_engine import render_samples, write_evidence_wav  # noqa: E402
from synth_forge.bank_quality import audit_preview_metrics  # noqa: E402
from synth_forge.glide_onset_metrics import (  # noqa: E402
    glide_onset_fold_db,
    instantaneous_hz_series,
    oversampled_reference_render,
    probe_cases,
    render_with_legacy_percentile_bl,
)
from synth_forge.preview_dsp import pitch_glide_probe_metrics, synthesize_preview  # noqa: E402
from synth_forge.underground_bank import DEFAULT_BANK_PATH, load_bank, presets_from_document  # noqa: E402


def _median_cpu(render_fn, params, f0: float, rate: int, iterations: int = 40) -> float:
    times: list[float] = []
    for _ in range(iterations):
        t0 = time.perf_counter()
        render_fn(params, 0.35, rate, f0)
        times.append(time.perf_counter() - t0)
    return round(statistics.median(times) * 1000, 3)


def measure_row(
    label: str,
    params,
    f0: float,
    rate: int,
    *,
    window_ms: float = 35.0,
) -> dict[str, float]:
    duration = 1.0
    n = int(rate * duration)
    inst_series = instantaneous_hz_series(params, n, rate, fundamental_hz=f0)
    inst0 = float(inst_series[0])
    legacy = render_with_legacy_percentile_bl(params, duration, rate, f0)
    fixed = synthesize_preview(
        params, duration, rate, fundamental_hz=f0, onset_declick=True, apply_pitch_glide=True
    )
    pr221_flat = synthesize_preview(
        params, duration, rate, fundamental_hz=f0, onset_declick=True, apply_pitch_glide=False
    )
    ref = oversampled_reference_render(params, duration, rate, f0)
    from synth_forge.glide_onset_metrics import glide_splice_neighbor_rms_ratio

    return {
        "inst_hz_at_onset": round(inst0, 2),
        "splice_neighbor_rms_ratio_fixed": round(
            glide_splice_neighbor_rms_ratio(fixed, rate, center_ms=50.0), 4
        ),
        "fold_db_pr221_pitch_glide_off": round(
            glide_onset_fold_db(
                pr221_flat, rate, inst_hz_start=inst0, inst_hz_series=inst_series, window_ms=window_ms
            ),
            2,
        ),
        "fold_db_legacy_percentile_bl": round(
            glide_onset_fold_db(
                legacy, rate, inst_hz_start=inst0, inst_hz_series=inst_series, window_ms=window_ms
            ),
            2,
        ),
        "fold_db_fixed_lookahead_cap": round(
            glide_onset_fold_db(
                fixed, rate, inst_hz_start=inst0, inst_hz_series=inst_series, window_ms=window_ms
            ),
            2,
        ),
        "fold_db_oversampled_reference": round(
            glide_onset_fold_db(
                ref, rate, inst_hz_start=inst0, inst_hz_series=inst_series, window_ms=window_ms
            ),
            2,
        ),
    }


def build_metrics() -> dict[str, object]:
    rates = (44100, 48000, 96000)
    probes: dict[str, object] = {}
    for label, params, f0 in probe_cases():
        by_rate = {}
        for rate in rates:
            by_rate[str(rate)] = measure_row(label, params, f0, rate)
        n = int(44100 * 0.9)
        ratio = params.pitch_glide
        from synth_forge.preview_dsp import _pitch_ratio_series

        inst = f0 * _pitch_ratio_series(n, 44100, ratio, params.category)
        glide_span = pitch_glide_probe_metrics(inst, 44100)["pitch_glide_span_hz"]
        by_rate["glide_span_hz_44k"] = glide_span
        probes[label] = by_rate

    params = probe_cases()[0][1]  # high_808_slide
    f0 = probe_cases()[0][2]
    cpu = {
        "median_ms_legacy": _median_cpu(render_with_legacy_percentile_bl, params, f0, 44100),
        "median_ms_fixed": _median_cpu(
            lambda p, d, r, hz: synthesize_preview(
                p, d, r, fundamental_hz=hz, apply_pitch_glide=True
            ),
            params,
            f0,
            44100,
        ),
    }
    return {"onset_probe": probes, "cpu_median_44k_high_808_slide": cpu}


def _write_plots(out_dir: Path) -> list[str]:
    import matplotlib.pyplot as plt

    out_dir.mkdir(parents=True, exist_ok=True)
    _, params, f0 = probe_cases()[0]
    rate = 44100
    win = int(0.035 * rate)
    duration = 0.12
    legacy = render_with_legacy_percentile_bl(params, duration, rate, f0)
    fixed = synthesize_preview(
        params, duration, rate, fundamental_hz=f0, apply_pitch_glide=True
    )
    inst0 = float(instantaneous_hz_series(params, win, rate, fundamental_hz=f0)[0])

    from scipy.fft import rfft

    fig, ax = plt.subplots(figsize=(9, 4.8))
    for wav, label, color, ls in (
        (legacy, "Before (8th-pct harmonic cap, glide)", "#ea580c", "-"),
        (fixed, "After (lookahead pitch cap, glide)", "#0284c7", "--"),
    ):
        spec = 20 * np.log10(np.abs(rfft(wav[:win])) + 1e-9)
        freqs = np.fft.rfftfreq(win, 1 / rate)
        ax.plot(freqs, spec, label=label, color=color, linewidth=1.0, linestyle=ls)
    ax.axvline(inst0 * 8, color="#666", linestyle=":", linewidth=0.8, alpha=0.6)
    ax.set_xlim(0, 12000)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.set_title(f"Glide onset spectrum (first 35 ms, high 808 slide, onset≈{inst0:.0f} Hz)")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="upper right", fontsize=9)
    p1 = out_dir / "glide_onset_spectrum.png"
    fig.tight_layout()
    fig.savefig(p1, dpi=150)
    plt.close(fig)
    return [p1.name]


def render_demos(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    for label, params, _ in probe_cases():
        write_evidence_wav(params, out_dir / f"demo_{label}_onset_fix.wav", duration=0.45)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--json-out", type=Path, required=True)
    parser.add_argument("--phase", default="after_glide_onset_fix")
    parser.add_argument("--plots-dir", type=Path, default=None)
    parser.add_argument("--wav-dir", type=Path, default=None)
    args = parser.parse_args()
    body = build_metrics()
    presets = presets_from_document(load_bank(DEFAULT_BANK_PATH))
    metrics: dict[str, object] = {
        "phase": args.phase,
        "weakness": "High-pitch glide: 8th-pct harmonic cap vs settled pitch folds partials (sub-55 Hz not in scope).",
        "baseline": "legacy_percentile_bl vs fixed_lookahead_cap; pr221 row = same params with pitch_glide off.",
        "measurement": {
            "onset_window_ms": 35,
            "note": "fold_db = non-harmonic HF energy / total in onset window vs inst_hz at t=0.",
        },
        **body,
        "bank_preview_gate": audit_preview_metrics(presets),
    }
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.plots_dir:
        metrics["plots"] = _write_plots(args.plots_dir)
        args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.wav_dir:
        render_demos(args.wav_dir)


if __name__ == "__main__":
    main()