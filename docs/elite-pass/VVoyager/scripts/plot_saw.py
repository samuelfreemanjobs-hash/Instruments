#!/usr/bin/env python3
"""Saw OSC alias stress (MIDI 88 @ 48 kHz): spectra before/after pass #5."""
from __future__ import annotations

from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]


def read_wav_mono(path: Path) -> tuple[np.ndarray, int]:
    import struct
    import wave

    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        raw = w.readframes(w.getnframes())
        if w.getsampwidth() == 3:
            samples = []
            for i in range(0, len(raw), 3):
                v = raw[i] | (raw[i + 1] << 8) | (raw[i + 2] << 16)
                if v & 0x800000:
                    v -= 1 << 24
                samples.append(v / 8388608.0)
            x = np.array(samples, dtype=np.float64)
        else:
            x = np.array(struct.unpack(f"<{len(raw)//2}h", raw), dtype=np.float64) / 32768.0
    return x, sr


def spectrum_db(x: np.ndarray, sr: int, fft_order: int = 14) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << fft_order
    start = len(x) // 4
    seg = x[start : start + n]
    if len(seg) < n:
        seg = np.pad(seg, (0, n - len(seg)))
    win = 0.5 * (1.0 - np.cos(2.0 * np.pi * np.arange(n) / max(1, n - 1)))
    mag = np.abs(np.fft.rfft(seg * win))[: n // 2]
    freqs = np.fft.rfftfreq(n, 1.0 / sr)[: n // 2]
    db = 20.0 * np.log10(mag + 1e-12)
    return freqs, db


def plot_pair(before: Path, after: Path, out: Path) -> None:
    xb, sr = read_wav_mono(before)
    xa, _ = read_wav_mono(after)
    fb, db_b = spectrum_db(xb, sr)
    fa, db_a = spectrum_db(xa, sr)
    m = min(len(fb), len(fa))
    fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
    axes[0].plot(fb[:m], db_b[:m], label="before", alpha=0.85)
    axes[0].plot(fa[:m], db_a[:m], label="after", alpha=0.85)
    axes[0].set_ylabel("Magnitude (dB)")
    axes[0].set_title("V Voyager — saw alias stress (OSC1 saw, MIDI 88, 48 kHz)")
    axes[0].legend(loc="upper right")
    axes[0].set_xlim(0, 14000)
    axes[0].grid(True, alpha=0.25)
    delta = db_a[:m] - db_b[:m]
    axes[1].plot(fb[:m], delta, color="#c44e52")
    axes[1].axhline(0, color="#333", lw=0.8)
    axes[1].set_ylabel("Δ after−before (dB)")
    axes[1].set_xlabel("Frequency (Hz)")
    axes[1].grid(True, alpha=0.25)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=150)
    plt.close(fig)


if __name__ == "__main__":
    before = ROOT / "demo_saw_before_pass5.wav"
    if not before.is_file():
        before = ROOT / "demo_saw.wav"  # fallback if only one snapshot exists
    after = ROOT / "demo_saw.wav"
    plot_pair(before, after, ROOT / "saw_alias_compare.png")
    plot_pair(before, after, Path("/opt/cursor/artifacts/vvoyager_saw_alias_compare.png"))
    print("Wrote saw_alias_compare.png")