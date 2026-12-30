#!/usr/bin/env python3
"""CHORD ENGINE elite pass #6 — legato click + spectrum plots."""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def load_mono_wav(path: Path) -> tuple[np.ndarray, float]:
    with wave.open(str(path), "rb") as wf:
        sr = float(wf.getframerate())
        n = wf.getnframes()
        raw = wf.readframes(n)
        x = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
        return x, sr


def spectrum_png(wav: Path, out: Path, title: str) -> None:
    x, sr = load_mono_wav(wav)
    n = min(len(x), 1 << 15)
    x = x[-n:]
    win = np.hanning(n)
    spec = np.fft.rfft(x * win)
    mag = 20.0 * np.log10(np.maximum(np.abs(spec), 1e-12) / n + 1e-12)
    freqs = np.fft.rfftfreq(n, 1.0 / sr)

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


def legato_click_by_sr(metrics: dict, out: Path) -> None:
    before = metrics.get("before_by_sample_rate_hz", {})
    after = metrics.get("after_by_sample_rate_hz", {})
    rates = sorted(set(before) | set(after), key=float)
    bvals = [before.get(r, {}).get("chord_step_switch_click_dbfs", -120.0) for r in rates]
    avals = [after.get(r, {}).get("chord_step_switch_click_dbfs", -120.0) for r in rates]
    x = np.arange(len(rates))
    width = 0.35
    fig, ax = plt.subplots(figsize=(8, 4.5))
    ax.bar(x - width / 2, bvals, width, label="Before (PR #244 / pass #5)", color="#c44e52")
    ax.bar(x + width / 2, avals, width, label="After (bus crossfade)", color="#2d6cdf")
    ax.set_ylabel("dBFS (more negative = quieter)")
    ax.set_title("Legato progression-step HP click by sample rate")
    ax.set_xticks(x, [f"{float(r):.0f} Hz" for r in rates])
    ax.legend()
    ax.grid(True, axis="y", alpha=0.25)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=120)
    plt.close(fig)


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    args = p.parse_args()
    d = args.evidence_dir
    metrics = json.loads((d / "metrics.json").read_text())

    trap_before = d / "wavs/before/demo_trap_chord.wav"
    trap_after = d / "wavs/after/demo_trap_chord.wav"
    if trap_before.is_file():
        spectrum_png(
            trap_before,
            d / "plots/spectrum_trap_chord_before.png",
            "Trap chord spectrum — before (48 kHz)",
        )
    if trap_after.is_file():
        spectrum_png(
            trap_after,
            d / "plots/spectrum_trap_chord_after.png",
            "Trap chord spectrum — after (48 kHz)",
        )
    legato_click_by_sr(metrics, d / "plots/pass6_legato_click_by_sr.png")


if __name__ == "__main__":
    main()