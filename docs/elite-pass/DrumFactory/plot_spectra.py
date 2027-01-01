#!/usr/bin/env python3
"""Render before/after spectrum PNGs for elite-pass evidence."""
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
    raise SystemExit("matplotlib required for spectrum plots") from e


def load_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        raw = w.readframes(n)
    if w.getsampwidth() == 2:
        x = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    else:
        raise ValueError(f"unsupported width {w.getsampwidth()}")
    return x, sr


def spectrum_db(x: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << int(math.ceil(math.log2(max(len(x), 512))))
    win = np.hanning(min(len(x), n))
    buf = np.zeros(n)
    m = min(len(x), n)
    buf[:m] = x[:m] * win[:m]
    mag = np.abs(np.fft.rfft(buf))
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    mag = 20.0 * np.log10(mag / (np.max(mag) + 1e-12) + 1e-12)
    return freqs, mag


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--before", type=Path, required=True)
    ap.add_argument("--after", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--voice", default="kick")
    args = ap.parse_args()

    x0, sr0 = load_mono_wav(args.before / f"demo_{args.voice}.wav")
    x1, sr1 = load_mono_wav(args.after / f"demo_{args.voice}.wav")
    f0, m0 = spectrum_db(x0, sr0)
    f1, m1 = spectrum_db(x1, sr1)

    fig, ax = plt.subplots(figsize=(10, 4), dpi=120)
    ax.plot(f0, m0, label="before", color="#c45c26", alpha=0.85, linewidth=1.0)
    ax.plot(f1, m1, label="after", color="#2a9d8f", alpha=0.9, linewidth=1.0)
    ax.set_xlim(20, min(sr0, sr1) / 2)
    ax.set_ylim(-90, 5)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB, norm peak)")
    ax.set_title(f"MemphisPhonkFactory — {args.voice} spectrum")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="upper right")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    fig.tight_layout()
    fig.savefig(args.out)
    plt.close(fig)
    print(args.out)


if __name__ == "__main__":
    main()