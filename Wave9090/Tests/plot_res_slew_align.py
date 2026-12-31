#!/usr/bin/env python3
"""Pass 8: trap resonance automation — block-edge |Δsample| before vs after."""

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


def block_edge_max_db(x: np.ndarray, sr: int, i0: int, i1: int, block: int = 64) -> float:
    seg = x[i0:i1]
    sustain = float(np.sqrt(np.mean(seg * seg)) + 1e-12)
    jumps = []
    for i in range(1, len(seg)):
        g = i0 + i
        if g % block == 0:
            jumps.append(abs(seg[i] - seg[i - 1]))
    edge = max(jumps) if jumps else 0.0
    return 20.0 * np.log10(edge / sustain + 1e-12)


def main() -> None:
    before_path = REPO_EVIDENCE / "audio" / "trap-res-automation-before.wav"
    after_path = REPO_EVIDENCE / "audio" / "trap-res-automation-after.wav"
    b, sr = read_wav_mono(before_path)
    a, _ = read_wav_mono(after_path)
    i0, i1 = int(0.4 * sr), int(1.8 * sr)
    edge_b = block_edge_max_db(b, sr, i0, i1)
    edge_a = block_edge_max_db(a, sr, i0, i1)

    t_ms = np.arange(len(b)) / sr * 1000.0
    d_b = np.abs(np.diff(b, prepend=b[0]))
    d_a = np.abs(np.diff(a, prepend=a[0]))

    fig, axes = plt.subplots(2, 1, figsize=(10, 5), sharex=True)
    axes[0].plot(t_ms, b, lw=0.5, color="#666", label="before")
    axes[0].plot(t_ms, a, lw=0.5, color="#2a8", alpha=0.7, label="after")
    axes[0].set_ylabel("amp")
    axes[0].set_title(
        f"Trap res automation (block=64) block-edge jump vs sustain: "
        f"before {edge_b:.2f} dB → after {edge_a:.2f} dB (Δ {edge_b - edge_a:+.2f} dB)"
    )
    axes[0].legend(loc="upper right", fontsize=8)
    axes[1].plot(t_ms, d_b, lw=0.6, label="before |Δ|", alpha=0.85)
    axes[1].plot(t_ms, d_a, lw=0.6, label="after |Δ|", alpha=0.85)
    axes[1].set_ylabel("|Δsample|")
    axes[1].set_xlabel("ms")
    axes[1].legend(loc="upper right")
    fig.tight_layout()
    for out in (
        ARTIFACTS / "wave9090-res-slew-align-waveform.png",
        REPO_EVIDENCE / "wave9090-res-slew-align-waveform.png",
    ):
        out.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(out, dpi=120)
    print("wrote", REPO_EVIDENCE / "wave9090-res-slew-align-waveform.png")


if __name__ == "__main__":
    main()