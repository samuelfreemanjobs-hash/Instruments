#!/usr/bin/env python3
"""Plot pulse demo spectra for elite-pass evidence (before checkout optional)."""
from __future__ import annotations

import struct
import wave
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]


def read_wav_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        raw = w.readframes(n)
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


def spectrum_db(x: np.ndarray, sr: int, fft_size: int = 16384) -> tuple[np.ndarray, np.ndarray]:
    start = len(x) // 4
    seg = x[start : start + fft_size]
    if len(seg) < fft_size:
        seg = np.pad(seg, (0, fft_size - len(seg)))
    win = 0.5 * (1.0 - np.cos(2.0 * np.pi * np.arange(fft_size) / (fft_size - 1)))
    mag = np.abs(np.fft.rfft(seg * win))
    db = 20.0 * np.log10(mag + 1e-12)
    freqs = np.fft.rfftfreq(fft_size, 1.0 / sr)
    return freqs, db


def plot_pair(
    freqs: np.ndarray,
    db: np.ndarray,
    out: Path,
    title: str,
    ymax: float = 30.0,
) -> None:
    fig, ax = plt.subplots(figsize=(10, 4), dpi=120)
    mask = freqs <= 12000.0
    ax.plot(freqs[mask], db[mask], color="#F4A62A", linewidth=0.8)
    ax.set_xlim(0, 12000)
    ax.set_ylim(-90, ymax)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.set_title(title)
    ax.grid(True, alpha=0.25)
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)


def main() -> None:
    after_wav = ROOT / "demo_pulse.wav"
    if not after_wav.is_file():
        raise SystemExit(f"Missing {after_wav}; run VoyagerEliteMetrics first.")

    x, sr = read_wav_mono(after_wav)
    f, db = spectrum_db(x, sr)
    plot_pair(f, db, ROOT / "spectrum_pulse_after.png", "Pulse osc — after PolyBLEP (48 kHz)")

    before_wav = ROOT / "demo_pulse_before.wav"
    if before_wav.is_file():
        xb, _ = read_wav_mono(before_wav)
        fb, dbb = spectrum_db(xb, sr)
        plot_pair(fb, dbb, ROOT / "spectrum_pulse_before.png", "Pulse osc — before PolyBLEP (48 kHz)")
    else:
        # Single-file mode: still emit after plot; note in README to capture before from metrics_before commit.
        print("No demo_pulse_before.wav; only spectrum_pulse_after.png written.")


if __name__ == "__main__":
    main()