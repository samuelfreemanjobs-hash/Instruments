#!/usr/bin/env python3
"""CHORD ENGINE elite pass #2 — preview poly headroom plots."""
from __future__ import annotations

import argparse
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def load_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        rate = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
        samples = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    return samples, rate


def spectrum_png(wav: Path, out: Path, title: str) -> None:
    x, rate = load_mono_wav(wav)
    n = min(len(x), 1 << 15)
    x = x[-n:]
    win = np.hanning(n)
    spec = np.fft.rfft(x * win)
    mag = 20.0 * np.log10(np.maximum(np.abs(spec), 1e-12) / n + 1e-12)
    freqs = np.fft.rfftfreq(n, 1.0 / rate)

    plt.figure(figsize=(9, 4))
    plt.plot(freqs, mag, linewidth=0.8, color="#2d6cdf")
    plt.xlim(0, 12000)
    plt.ylim(np.max(mag) - 90, np.max(mag) + 3)
    plt.xlabel("Frequency (Hz)")
    plt.ylabel("Level (dB, normalized FFT)")
    plt.title(title)
    plt.grid(True, alpha=0.25)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def peak_dbfs(wav: Path) -> float:
    x, _ = load_mono_wav(wav)
    peak = float(np.max(np.abs(x)))
    if peak <= 1e-12:
        return -120.0
    return 20.0 * np.log10(peak)


def peak_bar_chart(before_wav: Path, after_wav: Path, out: Path, title: str) -> None:
    before_db = peak_dbfs(before_wav)
    after_db = peak_dbfs(after_wav)
    labels = ["Before", "After"]
    values = [before_db, after_db]
    colors = ["#c44e52", "#2d6cdf"]

    plt.figure(figsize=(6, 4))
    bars = plt.bar(labels, values, color=colors)
    plt.ylabel("Peak (dBFS)")
    plt.title(title)
    plt.ylim(min(values) - 6, max(values) + 6)
    for bar, val in zip(bars, values):
        plt.text(bar.get_x() + bar.get_width() / 2, val + 0.4, f"{val:.1f} dBFS", ha="center")
    plt.grid(True, axis="y", alpha=0.25)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    args = p.parse_args()
    d = args.evidence_dir
    wav_b = d / "wavs" / "before"
    wav_a = d / "wavs" / "after"
    plots = d / "plots"

    spectrum_png(
        wav_b / "dense_8voice_before.wav",
        plots / "spectrum_dense_8voice_before.png",
        "8-voice dense trap voicing — before (fixed 0.15/voice gain)",
    )
    spectrum_png(
        wav_a / "dense_8voice_after.wav",
        plots / "spectrum_dense_8voice_after.png",
        "8-voice dense voicing — after (1/N voice gain + smooth release)",
    )
    peak_bar_chart(
        wav_b / "dense_8voice_before.wav",
        wav_a / "dense_8voice_after.wav",
        plots / "peak_dense_8voice_before_after.png",
        "8-voice demo peak — poly gain staging (normalized to −0.5 dBFS)",
    )


if __name__ == "__main__":
    main()