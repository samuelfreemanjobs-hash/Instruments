#!/usr/bin/env python3
"""Plot spectrum PNGs from mono WAV renders (CHORD ENGINE elite pass)."""
from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def load_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    import wave

    with wave.open(str(path), "rb") as wf:
        rate = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
        width = wf.getsampwidth()
        if width == 2:
            samples = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
        elif width == 3:
            # 24-bit packed
            a = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
            ints = (a[:, 0].astype(np.int32) | (a[:, 1].astype(np.int32) << 8) | (a[:, 2].astype(np.int32) << 16))
            mask = ints & 0x800000
            ints = np.where(mask != 0, ints - 0x1000000, ints)
            samples = ints.astype(np.float64) / (2**23)
        else:
            raise ValueError(f"unsupported width {width}")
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
    plt.plot(freqs, mag, linewidth=0.8)
    plt.xlim(0, 12000)
    plt.ylim(np.max(mag) - 90, np.max(mag) + 3)
    plt.xlabel("Hz")
    plt.ylabel("dB (normalized FFT)")
    plt.title(title)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--before", type=Path, required=True)
    p.add_argument("--after", type=Path, required=True)
    p.add_argument("--out-dir", type=Path, required=True)
    args = p.parse_args()

    spectrum_png(
        args.before,
        args.out_dir / "spectrum_midi84_before.png",
        "MIDI 84 preview tone — before (main)",
    )
    spectrum_png(
        args.after,
        args.out_dir / "spectrum_midi84_after.png",
        "MIDI 84 preview tone — after (PolyBLEP + envelopes)",
    )


if __name__ == "__main__":
    main()