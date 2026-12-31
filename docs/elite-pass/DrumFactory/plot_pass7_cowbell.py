#!/usr/bin/env python3
"""Pass-7 cowbell evidence: before/after spectra + onset waveform."""
from __future__ import annotations

import argparse
import math
import wave
from pathlib import Path

import numpy as np

try:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
except ImportError as e:
    raise SystemExit("matplotlib required") from e


def load_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        raw = w.readframes(n)
    x = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    return x, sr


def spectrum_db(x: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << int(math.ceil(math.log2(max(len(x), 512))))
    m = min(len(x), n)
    win = np.hanning(m)
    buf = np.zeros(n)
    buf[:m] = x[:m] * win
    mag = np.abs(np.fft.rfft(buf))
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    mag_db = 20.0 * np.log10(mag / (np.max(mag) + 1e-12) + 1e-12)
    return freqs, mag_db


def band_rel_db(x: np.ndarray, sr: int, f0: float, f1: float) -> float:
    n = 1 << int(math.ceil(math.log2(max(len(x), 512))))
    m = min(len(x), n)
    win = np.hanning(m)
    buf = np.zeros(n)
    buf[:m] = x[:m] * win
    re = np.fft.rfft(buf)
    mag2 = re.real**2 + re.imag**2
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    e_all = mag2[1:].sum()
    mask = (freqs[1:] >= f0) & (freqs[1:] <= f1)
    e_band = mag2[1:][mask].sum()
    return float(10.0 * np.log10(e_band / e_all + 1e-12))


def tail_peak_dbfs(x: np.ndarray, tail: int = 128) -> float:
    seg = x[-tail:] if len(x) >= tail else x
    peak = float(np.max(np.abs(seg)))
    return 20.0 * math.log10(peak + 1e-12)


def max_step(x: np.ndarray, count: int = 256) -> float:
    lim = min(count, len(x))
    mx = 0.0
    for i in range(1, lim):
        mx = max(mx, abs(x[i] - x[i - 1]))
    return mx


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--before", type=Path, required=True)
    ap.add_argument("--after", type=Path, required=True)
    ap.add_argument("--out-spectrum", type=Path, required=True)
    ap.add_argument("--out-waveform", type=Path, required=True)
    args = ap.parse_args()

    x0, sr0 = load_mono_wav(args.before / "demo_cowbell.wav")
    x1, sr1 = load_mono_wav(args.after / "demo_cowbell.wav")
    f0, m0 = spectrum_db(x0, sr0)
    f1, m1 = spectrum_db(x1, sr1)
    delta = m1 - np.interp(f1, f0, m0)

    fig, axes = plt.subplots(1, 3, figsize=(14, 4), dpi=120)
    for ax, data, title, color in (
        (axes[0], m0, "Before", "#c45c26"),
        (axes[1], m1, "After", "#2a9d8f"),
        (axes[2], delta, "Delta (after − before)", "#264653"),
    ):
        freqs = f0 if title != "After" else f1
        ax.plot(freqs, data, color=color, linewidth=1.0)
        ax.axvspan(15000, 22000, color="#888888", alpha=0.12)
        ax.set_xlim(20, min(sr0, sr1) / 2)
        ax.set_ylim(-90, 5)
        ax.set_xlabel("Hz")
        ax.set_ylabel("dB (norm peak)")
        ax.set_title(title)
        ax.grid(True, alpha=0.25)
    hf0 = band_rel_db(x0, sr0, 15000, 22000)
    hf1 = band_rel_db(x1, sr1, 15000, 22000)
    st0, st1 = max_step(x0), max_step(x1)
    tail0, tail1 = tail_peak_dbfs(x0), tail_peak_dbfs(x1)
    fig.suptitle(
        f"Cowbell gate — 15–22 kHz rel: {hf0:.1f} → {hf1:.1f} dB | "
        f"max step (256): {st0:.3f} → {st1:.3f} | tail (128): {tail0:.1f} → {tail1:.1f} dBFS",
        fontsize=10,
    )
    fig.tight_layout()
    args.out_spectrum.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(args.out_spectrum)
    plt.close(fig)

    n = min(512, len(x0), len(x1))
    t_ms = np.arange(n) / sr0 * 1000.0
    fig2, ax2 = plt.subplots(figsize=(10, 3.5), dpi=120)
    ax2.plot(t_ms, x0[:n], label="before", color="#c45c26", alpha=0.8, linewidth=0.9)
    ax2.plot(t_ms, x1[:n], label="after", color="#2a9d8f", alpha=0.85, linewidth=0.9)
    ax2.set_xlabel("Time (ms)")
    ax2.set_ylabel("Amplitude")
    ax2.set_title("Cowbell onset (first 512 samples @ 48 kHz)")
    ax2.legend()
    ax2.grid(True, alpha=0.25)
    fig2.tight_layout()
    fig2.savefig(args.out_waveform)
    plt.close(fig2)
    print(args.out_spectrum)
    print(args.out_waveform)


if __name__ == "__main__":
    main()