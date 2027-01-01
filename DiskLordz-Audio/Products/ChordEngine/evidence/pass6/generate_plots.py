#!/usr/bin/env python3
"""CHORD ENGINE elite pass #6 — voicing parameter lag + preview spectrum."""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def load_mono_wav(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as wf:
        raw = wf.readframes(wf.getnframes())
        return np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0


def spectrum_png(wav: Path, out: Path, title: str, sample_rate: float = 48000.0) -> None:
    x = load_mono_wav(wav)
    n = min(len(x), 1 << 15)
    x = x[-n:]
    win = np.hanning(n)
    spec = np.fft.rfft(x * win)
    mag = 20.0 * np.log10(np.maximum(np.abs(spec), 1e-12) / n + 1e-12)
    freqs = np.fft.rfftfreq(n, 1.0 / sample_rate)

    plt.figure(figsize=(9, 4))
    plt.plot(freqs, mag, linewidth=0.8, color="#2d6cdf")
    plt.xlim(0, 12000)
    plt.ylim(np.max(mag) - 90, np.max(mag) + 3)
    plt.xlabel("Hz")
    plt.ylabel("dB (normalized FFT)")
    plt.title(title)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def lag_bars(metrics: dict, out: Path) -> None:
    before_map = {float(k): v for k, v in metrics["before_parent_branch"].items()}
    after_map = {float(k): v for k, v in metrics["after_this_pr"].items() if k != "preview_synth"}
    rates = sorted(before_map)
    before = [before_map[r]["voicing_param_lag_semitones"] for r in rates]
    after = [after_map[r]["voicing_param_lag_semitones"] for r in rates]
    x = np.arange(len(rates))
    width = 0.35
    fig, ax = plt.subplots(figsize=(7, 4))
    ax.bar(x - width / 2, before, width, label="Before (stale voicing)", color="#c44e52")
    ax.bar(x + width / 2, after, width, label="After (live retarget)", color="#2d6cdf")
    ax.set_ylabel("Max pitch mismatch (semitones)")
    ax.set_title("Pass #6 — voicing parameter lag during audition")
    ax.set_xticks(x, [f"{r} Hz" for r in rates])
    ax.legend()
    ax.grid(True, axis="y", alpha=0.25)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=120)
    plt.close(fig)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--evidence-dir", type=Path, required=True)
    args = ap.parse_args()
    d = args.evidence_dir
    metrics = json.loads((d / "metrics.json").read_text())
    lag_bars(metrics, d / "plots/pass6_voicing_lag_bars.png")

    after_preview = d / "wavs/after/demo_single_c6.wav"
    if after_preview.is_file():
        spectrum_png(
            after_preview,
            d / "plots/spectrum_midi84_after.png",
            "Preview synth MIDI 84 (post-pass, timbre unchanged)",
        )


if __name__ == "__main__":
    main()