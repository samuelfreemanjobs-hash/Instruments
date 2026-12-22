#!/usr/bin/env python3
"""Trap filter-scrape stress: high resonance + stepped cutoff (before/after + delta)."""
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


def peak_consecutive_delta_dbfs(x: np.ndarray) -> float:
    prev = 0.0
    worst = 0.0
    for s in x:
        worst = max(worst, abs(float(s) - prev))
        prev = float(s)
    return 20.0 * np.log10(worst + 1e-12)


def plot_pair(before: Path, after: Path, out: Path) -> None:
    xb, sr = read_wav_mono(before)
    xa, _ = read_wav_mono(after)
    n = min(len(xb), len(xa))
    xb, xa = xb[:n], xa[:n]
    t = np.arange(n) / sr
    delta = xa - xb
    db_before = peak_consecutive_delta_dbfs(xb)
    db_after = peak_consecutive_delta_dbfs(xa)
    y_lim = 1.05

    fig, axes = plt.subplots(3, 1, figsize=(10, 7), dpi=120, sharex=True)
    axes[0].plot(t, xb, color="#F4A62A", linewidth=0.55)
    axes[0].set_ylabel("Amp")
    axes[0].set_ylim(-y_lim, y_lim)
    axes[0].set_title(f"Filter scrape — before (Δ_peak {db_before:.2f} dBFS)")
    axes[0].grid(True, alpha=0.25)

    axes[1].plot(t, xa, color="#4CB5FF", linewidth=0.55)
    axes[1].set_ylabel("Amp")
    axes[1].set_ylim(-y_lim, y_lim)
    axes[1].set_title(f"Filter scrape — after resonance smooth + Q track (Δ_peak {db_after:.2f} dBFS)")
    axes[1].grid(True, alpha=0.25)

    axes[2].plot(t, delta, color="#9BE564", linewidth=0.55)
    axes[2].set_xlabel("Time (s)")
    axes[2].set_ylabel("After − before")
    d_lim = max(0.15, float(np.max(np.abs(delta))) * 1.1)
    axes[2].set_ylim(-d_lim, d_lim)
    axes[2].set_title(f"Delta (gate metric improvement {db_after - db_before:.2f} dB on Δ_peak)")
    axes[2].grid(True, alpha=0.25)

    for ax in axes:
        ax.set_xlim(0, min(0.55, t[-1] if len(t) else 0.55))

    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)


def main() -> None:
    before = ROOT / "demo_filter_scrape_before.wav"
    after = ROOT / "demo_filter_scrape.wav"
    if not before.is_file():
        raise SystemExit(f"Missing {before}")
    if not after.is_file():
        raise SystemExit(f"Missing {after}")
    plot_pair(before, after, ROOT / "filter_scrape_compare.png")
    plot_pair(before, after, Path("/opt/cursor/artifacts/vvoyager_filter_scrape_compare.png"))


if __name__ == "__main__":
    main()