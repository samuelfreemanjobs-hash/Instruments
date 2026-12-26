#!/usr/bin/env python3
"""Time-domain zipper stress (resonant 808-style cutoff steps)."""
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


def plot_wave(path: Path, out: Path, title: str) -> float:
    x, sr = read_wav_mono(path)
    peak_db = 20.0 * np.log10(np.max(np.abs(x)) + 1e-12)
    t = np.arange(len(x)) / sr
    fig, ax = plt.subplots(figsize=(10, 3.5), dpi=120)
    ax.plot(t, x, color="#4CB5FF", linewidth=0.55)
    ax.set_xlim(0, min(0.55, t[-1]))
    ax.set_ylim(-1.05, 1.05)
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Amplitude")
    ax.set_title(f"{title} (peak {peak_db:.1f} dBFS)")
    ax.grid(True, alpha=0.25)
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)
    return peak_db


def main() -> None:
    after = ROOT / "demo_zipper.wav"
    before = ROOT / "demo_zipper_before.wav"
    if not after.is_file():
        raise SystemExit(f"Missing {after}")
    plot_wave(after, ROOT / "zipper_after.png", "Cutoff zipper stress — after smoothing")
    if before.is_file():
        plot_wave(before, ROOT / "zipper_before.png", "Cutoff zipper stress — before smoothing")


if __name__ == "__main__":
    main()