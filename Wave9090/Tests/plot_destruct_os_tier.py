#!/usr/bin/env python3
"""Plot destructive OS tier automation demo (pass 9)."""
from __future__ import annotations

import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
AUDIO = ROOT / "docs" / "elite-pass" / "audio"
OUT = ROOT / "docs" / "elite-pass" / "wave9090-destruct-os-tier-waveform.png"
REPORT = ROOT / "docs" / "elite-pass" / "wave9090-destruct-os-tier-report.txt"


def load_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        data = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768.0
    return data, sr


def main() -> None:
    before, sr = load_mono(AUDIO / "destruct-os-tier-before.wav")
    after, _ = load_mono(AUDIO / "destruct-os-tier-after.wav")
    t = np.arange(len(before)) / sr
    idx = int(0.4 * sr)
    win = int(1.4 * sr)
    t_w = t[idx : idx + win]
    b_w = before[idx : idx + win]
    a_w = after[idx : idx + win]
    jump_b = np.max(np.abs(np.diff(b_w)))
    jump_a = np.max(np.abs(np.diff(a_w)))

    fig, ax = plt.subplots(2, 1, figsize=(12, 5), sharex=True)
    ax[0].plot(t_w, b_w, color="#c44", lw=0.7, label="Before (control-rate tier)")
    ax[0].plot(t_w, a_w, color="#2a8", lw=0.7, alpha=0.85, label="After (hysteresis)")
    ax[0].set_ylabel("Amplitude")
    ax[0].legend(loc="upper right")
    ax[0].set_title(f"Phonk destruct OS tier block automation @ 44.1 kHz (max |Δ|: {jump_b:.4f} → {jump_a:.4f})")

    ax[1].plot(t_w[1:], np.abs(np.diff(b_w)), color="#c44", lw=0.8, label="|Δ| before")
    ax[1].plot(t_w[1:], np.abs(np.diff(a_w)), color="#2a8", lw=0.8, label="|Δ| after")
    ax[1].set_ylabel("|Δ sample|")
    ax[1].set_xlabel("Time (s)")
    ax[1].legend(loc="upper right")
    fig.tight_layout()
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=140)
    print("wrote", OUT)


if __name__ == "__main__":
    main()