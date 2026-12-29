#!/usr/bin/env python3
"""Pass 7: resonance automation demo — |Δsample| envelope before vs after."""

from __future__ import annotations

import struct
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np

REPO_EVIDENCE = Path(__file__).resolve().parents[1] / "docs" / "elite-pass"
ARTIFACTS = Path("/opt/cursor/artifacts")


def read_wav_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        raw = w.readframes(w.getnframes())
    samples = np.array(struct.unpack(f"<{len(raw) // 2}h", raw), dtype=np.float64) / 32767.0
    return samples, sr


def diff_rms_db(x: np.ndarray, i0: int, i1: int) -> float:
    seg = x[i0:i1]
    if len(seg) < 4:
        return -120.0
    d = np.diff(seg)
    diff_rms = float(np.sqrt(np.mean(d * d)))
    sig_rms = float(np.sqrt(np.mean(seg * seg)) + 1e-12)
    return 20.0 * np.log10(diff_rms / sig_rms + 1e-12)


def main() -> None:
    before_path = REPO_EVIDENCE / "audio" / "phonk-sub-automation-before.wav"
    after_path = REPO_EVIDENCE / "audio" / "phonk-sub-automation-after.wav"
    b, sr = read_wav_mono(before_path)
    a, _ = read_wav_mono(after_path)
    i0, i1 = int(0.4 * sr), int(1.8 * sr)
    db_b = diff_rms_db(b, i0, i1)
    db_a = diff_rms_db(a, i0, i1)

    t_ms = np.arange(len(b)) / sr * 1000.0
    d_b = np.abs(np.diff(b, prepend=b[0]))
    d_a = np.abs(np.diff(a, prepend=a[0]))

    fig, axes = plt.subplots(2, 1, figsize=(10, 5), sharex=True)
    axes[0].plot(t_ms, b, lw=0.5, color="#888")
    axes[0].set_ylabel("amp")
    axes[0].set_title(f"Phonk sub automation (block=64) diffRMS/signal: before {db_b:.1f} dB → after {db_a:.1f} dB")
    axes[1].plot(t_ms, d_b, lw=0.6, label="before |Δ|", alpha=0.85)
    axes[1].plot(t_ms, d_a, lw=0.6, label="after |Δ|", alpha=0.85)
    axes[1].set_ylabel("|Δsample|")
    axes[1].set_xlabel("ms")
    axes[1].legend(loc="upper right")
    fig.tight_layout()
    for out in (ARTIFACTS / "wave9090-param-smooth-waveform.png", REPO_EVIDENCE / "wave9090-param-smooth-waveform.png"):
        out.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(out, dpi=120)
    print("wrote", REPO_EVIDENCE / "wave9090-param-smooth-waveform.png")


if __name__ == "__main__":
    main()