#!/usr/bin/env python3
"""Pass-8 snare evidence: before/after spectra + onset waveform."""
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

    x0, sr0 = load_mono_wav(args.before / "demo_snare.wav")
    x1, sr1 = load_mono_wav(args.after / "demo_snare.wav")
    f0, m0 = spectrum_db(x0, sr0)
    f1, m1 = spectrum_db(x1, sr1)
    delta = m1 - np.interp(f1, f0, m0)

    fig, axes = plt.subplots(1, 3, figsize=(14, 4), dpi=120)
    for ax, data, title, color in (
        (axes[0], (f0, m0), "Before (pass #6 head)", "#c44"),
        (axes[1], (f1, m1), "After (pass #8)", "#2a6"),
        (axes[2], (f1, delta), "Δ (after − before)", "#555"),
    ):
        freqs, mag = data
        ax.plot(freqs, mag, color=color, lw=0.9)
        ax.axvspan(15000, 22000, color="#88f", alpha=0.15)
        ax.set_xlim(0, 24000)
        ax.set_ylim(-90, 5)
        ax.set_title(title)
        ax.set_xlabel("Hz")
        ax.set_ylabel("dB (norm peak)")
    b0 = band_rel_db(x0, sr0, 15000, 22000)
    b1 = band_rel_db(x1, sr1, 15000, 22000)
    st0 = max_step(x0)
    st1 = max_step(x1)
    fig.suptitle(
        f"Snare gate @ 48 kHz — 15–22 kHz: {b0:.1f} → {b1:.1f} dB rel | "
        f"max step (256): {st0:.3f} → {st1:.3f}",
        fontsize=10,
    )
    fig.tight_layout()
    args.out_spectrum.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(args.out_spectrum)
    plt.close()

    n = min(512, len(x0), len(x1))
    fig2, ax2 = plt.subplots(figsize=(10, 3), dpi=120)
    ax2.plot(x0[:n], label="before", color="#c44", lw=0.9)
    ax2.plot(x1[:n], label="after", color="#2a6", lw=0.9)
    ax2.set_title("Snare onset (first 512 samples)")
    ax2.legend(loc="upper right")
    ax2.set_xlabel("sample")
    fig2.tight_layout()
    fig2.savefig(args.out_waveform)
    plt.close()


if __name__ == "__main__":
    main()