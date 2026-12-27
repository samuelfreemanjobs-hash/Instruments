#!/usr/bin/env python3
"""Measure pitch_glide / 808 portamento in offline preview (elite pass #4)."""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from synth_forge.audio_engine import render_samples, write_evidence_wav  # noqa: E402
from synth_forge.models import SynthParameters  # noqa: E402
from synth_forge.preview_dsp import (  # noqa: E402
    _pitch_ratio_series,
    pitch_glide_probe_metrics,
)
from synth_forge.underground_bank import DEFAULT_BANK_PATH, load_bank, presets_from_document  # noqa: E402


def _808_probe() -> SynthParameters:
    return SynthParameters(
        category="sub_808",
        osc1_wave=0.12,
        osc2_wave=0.08,
        master_volume=0.88,
        amp_attack=0.008,
        amp_decay=0.55,
        amp_sustain=0.82,
        amp_release=0.72,
        filter_cutoff=0.22,
        filter_resonance=0.28,
        pitch_glide=0.42,
        lfo_depth=0.0,
        lfo_rate=0.0,
    )


def _bench(params: SynthParameters, *, apply_pitch_glide: bool, iterations: int = 50) -> dict[str, float]:
    t0 = time.perf_counter()
    for _ in range(iterations):
        render_samples(params, duration=1.2, apply_pitch_glide=apply_pitch_glide)
    elapsed = time.perf_counter() - t0
    return {
        "ms_per_render": round(elapsed / iterations * 1000, 3),
        "renders_per_sec": round(iterations / elapsed, 1),
    }


def build_comparison() -> dict[str, object]:
    probe_low = _808_probe().model_copy(update={"pitch_glide": 0.02})
    probe_high = _808_probe().model_copy(update={"pitch_glide": 0.55})
    sr = 44100
    f0 = 55.0

    def span_no_glide_dsp(p: SynthParameters, glide_val: float) -> float:
        n = int(sr * 0.9)
        ratio = _pitch_ratio_series(n, sr, 0.0, p.category)
        inst = f0 * ratio
        return pitch_glide_probe_metrics(inst, sr)["pitch_glide_span_hz"]

    # Legacy path: parameter stored but not applied (pass #3 baseline).
    legacy_low = render_samples(probe_low, duration=0.9, apply_pitch_glide=False)
    legacy_high = render_samples(probe_high, duration=0.9, apply_pitch_glide=False)
    from synth_forge.audio_engine import measure_audio

    m_ll = measure_audio(legacy_low, rate=sr, clamp_peak=False)
    m_lh = measure_audio(legacy_high, rate=sr, clamp_peak=False)
    legacy_centroid_delta = abs(m_ll["spectral_centroid_hz"] - m_lh["spectral_centroid_hz"])

    after_low = render_samples(probe_low, duration=0.9, apply_pitch_glide=True)
    after_high = render_samples(probe_high, duration=0.9, apply_pitch_glide=True)
    span_low = pitch_glide_probe_metrics(f0 * _pitch_ratio_series(len(after_low), sr, 0.02, "sub_808"), sr)
    span_high = pitch_glide_probe_metrics(f0 * _pitch_ratio_series(len(after_high), sr, 0.55, "sub_808"), sr)
    param_span_delta = abs(span_high["pitch_glide_span_hz"] - span_low["pitch_glide_span_hz"])

    reese = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.68,
        master_volume=0.8,
        filter_cutoff=0.38,
        lfo_depth=0.75,
        lfo_rate=0.55,
        pitch_glide=0.35,
        amp_attack=0.02,
    )
    return {
        "probe_f0_hz": f0,
        "legacy_pitch_glide_centroid_delta_hz": round(legacy_centroid_delta, 2),
        "legacy_glide_span_hz_low_vs_high": round(span_no_glide_dsp(probe_low, 0.02) - span_no_glide_dsp(probe_high, 0.55), 2),
        "after_glide_span_hz_glide_0.02": span_low,
        "after_glide_span_hz_glide_0.55": span_high,
        "after_param_span_delta_hz": round(param_span_delta, 2),
        "cpu_808_legacy_ignore_glide": _bench(probe_high, apply_pitch_glide=False, iterations=45),
        "cpu_808_with_glide": _bench(probe_high, apply_pitch_glide=True, iterations=45),
        "cpu_phonk_reese_lfo_with_glide": _bench(reese, apply_pitch_glide=True, iterations=30),
    }


def _bank_gate() -> dict[str, object]:
    if not DEFAULT_BANK_PATH.is_file():
        return {"skipped": True}
    from synth_forge.bank_quality import audit_preview_metrics

    presets = presets_from_document(load_bank(DEFAULT_BANK_PATH))
    return audit_preview_metrics(presets)


def _write_plots(out_dir: Path) -> list[str]:
    import matplotlib.pyplot as plt
    from scipy.signal import spectrogram

    out_dir.mkdir(parents=True, exist_ok=True)
    probe = _808_probe()
    sr = 44100
    before = render_samples(probe, duration=1.0, apply_pitch_glide=False)
    after = render_samples(probe, duration=1.0, apply_pitch_glide=True)

    fig, axes = plt.subplots(2, 1, figsize=(9, 5.5), sharex=True)
    for ax, wav, title, color in (
        (axes[0], before, "Before — pitch_glide ignored (flat f0)", "#ea580c"),
        (axes[1], after, "After — trap 808 portamento (sharp → root)", "#0284c7"),
    ):
        f, t, sxx = spectrogram(wav, fs=sr, nperseg=1024, noverlap=768)
        ax.pcolormesh(t * 1000, f, 10 * np.log10(sxx + 1e-12), shading="auto", cmap="magma")
        ax.set_ylabel("Hz")
        ax.set_ylim(20, 1800)
        ax.set_title(title, color="#111")
    axes[1].set_xlabel("Time (ms)")
    path = out_dir / "pitch_glide_spectrogram.png"
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)

    f0 = 55.0
    n = len(after)
    t_ms = np.arange(n) / sr * 1000
    ratio_after = _pitch_ratio_series(n, sr, probe.pitch_glide, probe.category)
    ratio_before = np.ones(n)
    fig2, ax2 = plt.subplots(figsize=(9, 4.2))
    ax2.plot(t_ms, f0 * ratio_before, label="Before (ignored)", color="#ea580c", linewidth=1.2)
    ax2.plot(t_ms, f0 * ratio_after, label="After (portamento)", color="#0284c7", linewidth=1.2)
    ax2.set_xlim(0, 320)
    ax2.set_xlabel("Time (ms)")
    ax2.set_ylabel("Fundamental (Hz)")
    ax2.set_title("sub_808 pitch_glide=0.42 — instantaneous fundamental")
    ax2.grid(True, alpha=0.25)
    ax2.legend(loc="upper right")
    path2 = out_dir / "pitch_glide_f0_track.png"
    fig2.tight_layout()
    fig2.savefig(path2, dpi=150)
    plt.close(fig2)
    return [path.name, path2.name]


def render_demo_wavs(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    write_evidence_wav(_808_probe(), out_dir / "demo_sub_808_glide.wav", duration=1.1)
    doc = load_bank(DEFAULT_BANK_PATH)
    presets = presets_from_document(doc)
    for cat in ("phonk_reese", "xd_trap_808"):
        preset = next(p for p in presets if p.parameters.category == cat)
        write_evidence_wav(preset.parameters, out_dir / f"demo_{cat}_glide.wav", duration=1.0)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--json-out", type=Path, required=True)
    parser.add_argument("--phase", default="after_pitch_glide_elite")
    parser.add_argument("--plots-dir", type=Path, default=None)
    parser.add_argument("--wav-dir", type=Path, default=None)
    args = parser.parse_args()
    cmp = build_comparison()
    metrics: dict[str, object] = {
        "phase": args.phase,
        "weakness": "pitch_glide stored in bank/UI but ignored by preview — 808 slide had zero effect.",
        "glide_probe": cmp,
        "bank_preview_gate": _bank_gate(),
    }
    if args.phase.startswith("after"):
        metrics["improvement"] = {
            "centroid_sensitivity_restored_hz": round(
                cmp["after_param_span_delta_hz"] - float(cmp["legacy_pitch_glide_centroid_delta_hz"]), 2
            ),
            "glide_span_at_0_55_hz": cmp["after_glide_span_hz_glide_0.55"]["pitch_glide_span_hz"],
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