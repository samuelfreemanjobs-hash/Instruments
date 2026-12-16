#!/usr/bin/env python3
"""Measure preview DSP: filter obedience, alias, resonance stability, CPU."""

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

from synth_forge.audio_engine import (  # noqa: E402
    measure_audio,
    preview_filter_centroid_sweep,
    render_samples,
    write_evidence_wav,
)
from synth_forge.models import SynthParameters  # noqa: E402
from synth_forge.underground_bank import DEFAULT_BANK_PATH, load_bank, presets_from_document  # noqa: E402


def _alias_energy_db(samples: np.ndarray, f0: float, rate: int = 44100) -> float:
    spec = np.abs(rfft(samples))
    freqs = np.fft.rfftfreq(len(samples), 1 / rate)
    nyq = rate / 2
    harm_mask = np.zeros_like(freqs, dtype=bool)
    for h in range(1, 80):
        hf = f0 * h
        if hf >= nyq - 50:
            break
        harm_mask |= np.abs(freqs - hf) < (25 + h * 2)
    alias_band = (freqs > min(6000, f0 * 8)) & (freqs < nyq - 100) & (~harm_mask)
    total_e = float(np.sum(spec**2) + 1e-12)
    alias_e = float(np.sum(spec[alias_band]**2))
    return 10 * math.log10(alias_e / total_e)


def _bench_cpu(params: SynthParameters, iterations: int = 150) -> dict[str, float]:
    t0 = time.perf_counter()
    for _ in range(iterations):
        render_samples(params, duration=1.2)
    elapsed = time.perf_counter() - t0
    return {
        "ms_per_render": round(elapsed / iterations * 1000, 3),
        "renders_per_sec": round(iterations / elapsed, 1),
    }


def _resonance_peak_db(params: SynthParameters, rate: int = 44100) -> float:
    hot = params.model_copy(
        update={"filter_cutoff": 0.35, "filter_resonance": 0.82, "osc1_wave": 0.65}
    )
    s = render_samples(hot, duration=0.6, rate=rate)
    spec = np.abs(rfft(s))
    freqs = np.fft.rfftfreq(len(s), 1 / rate)
    from synth_forge.preview_dsp import map_filter_cutoff_hz

    fc = map_filter_cutoff_hz(0.35)
    band = (freqs > fc * 0.7) & (freqs < fc * 1.35)
    floor = np.median(spec) + 1e-9
    return float(20 * math.log10((np.max(spec[band]) + 1e-9) / floor))


def build_metrics() -> dict[str, object]:
    cowbell = SynthParameters(
        category="phonk_cowbell",
        osc1_wave=0.95,
        master_volume=0.85,
        amp_attack=0.02,
        amp_decay=0.25,
        amp_sustain=0.7,
        amp_release=0.25,
        filter_cutoff=0.7,
        filter_resonance=0.4,
    )
    trap808 = SynthParameters(
        category="sub_808",
        osc1_wave=0.85,
        master_volume=0.9,
        amp_attack=0.02,
        amp_decay=0.3,
        amp_sustain=0.75,
        amp_release=0.45,
        filter_cutoff=0.25,
    )
    sr = 44100
    cb_samples = render_samples(cowbell, duration=2.0, rate=sr)
    sweep = preview_filter_centroid_sweep(cowbell, rate=sr)
    return {
        "phase": "after_preview_dsp_elite",
        "filter_obedience": {
            "phonk_cowbell": sweep,
            "notes": "Legacy preview ignored filter_cutoff (centroid delta ~0 Hz).",
        },
        "alias_phonk_cowbell_db": round(_alias_energy_db(cb_samples, 880.0, sr), 2),
        "resonance_passband_peak_db": round(_resonance_peak_db(cowbell), 2),
        "cpu_cowbell": _bench_cpu(cowbell),
        "bank_preview_gate": _bank_gate_snapshot(),
    }


def _bank_gate_snapshot() -> dict[str, object]:
    if not DEFAULT_BANK_PATH.is_file():
        return {"skipped": True}
    from synth_forge.bank_quality import audit_preview_metrics

    presets = presets_from_document(load_bank(DEFAULT_BANK_PATH))
    return audit_preview_metrics(presets)


def _write_plots(out_dir: Path) -> list[str]:
    import matplotlib.pyplot as plt

    out_dir.mkdir(parents=True, exist_ok=True)
    written: list[str] = []
    sr = 44100
    base = SynthParameters(category="phonk_cowbell", osc1_wave=0.95, master_volume=0.85)
    low = base.model_copy(update={"filter_cutoff": 0.08})
    high = base.model_copy(update={"filter_cutoff": 0.92})

    fig, ax = plt.subplots(figsize=(9, 4.5))
    specs_db: list[np.ndarray] = []
    for params, label, color in (
        (low, "Cutoff 0.08 (dark)", "#f97316"),
        (high, "Cutoff 0.92 (bright)", "#38bdf8"),
    ):
        s = render_samples(params, duration=0.35, rate=sr)
        spec = np.abs(rfft(s))
        freqs = np.fft.rfftfreq(len(s), 1 / sr)
        db = 20 * np.log10(spec + 1e-9)
        specs_db.append(db)
        ax.plot(freqs, db, label=label, color=color, linewidth=1.2)
    peak = max(float(np.max(d)) for d in specs_db)
    ax.set_xlim(0, 12000)
    ax.set_ylim(peak - 90, peak + 3)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.set_title("SynthForge preview: resonant lowpass obeys cutoff (phonk cowbell)")
    ax.grid(True, alpha=0.3)
    ax.legend(loc="upper right")
    path = out_dir / "filter_cutoff_spectrum.png"
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)
    written.append(path.name)

    fig2, ax2 = plt.subplots(figsize=(9, 4.5))
    s = render_samples(base.model_copy(update={"filter_cutoff": 0.7}), duration=1.0, rate=sr)
    spec = np.abs(rfft(s))
    freqs = np.fft.rfftfreq(len(s), 1 / sr)
    ax2.plot(freqs, 20 * np.log10(spec + 1e-9), color="#a78bfa", linewidth=1.0)
    ax2.set_xlim(0, 16000)
    ax2.set_xlabel("Frequency (Hz)")
    ax2.set_ylabel("Magnitude (dB)")
    ax2.set_title("Band-limited cowbell preview (alias-controlled harmonics)")
    ax2.grid(True, alpha=0.3)
    path2 = out_dir / "cowbell_alias_spectrum.png"
    fig2.tight_layout()
    fig2.savefig(path2, dpi=150)
    plt.close(fig2)
    written.append(path2.name)
    return written


def render_demo_wavs(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    doc = load_bank(DEFAULT_BANK_PATH)
    presets = presets_from_document(doc)
    cats = ["phonk_cowbell", "sub_808", "phonk_reese"]
    for cat in cats:
        preset = next(p for p in presets if p.parameters.category == cat)
        write_evidence_wav(preset.parameters, out_dir / f"demo_{cat}_dsp.wav")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--json-out", type=Path, required=True)
    parser.add_argument("--plots-dir", type=Path, default=None)
    parser.add_argument("--wav-dir", type=Path, default=None)
    args = parser.parse_args()
    metrics = build_metrics()
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.plots_dir:
        metrics["plots"] = _write_plots(args.plots_dir)
        args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.wav_dir:
        render_demo_wavs(args.wav_dir)


if __name__ == "__main__":
    main()