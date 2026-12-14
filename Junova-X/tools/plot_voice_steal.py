#!/usr/bin/env python3
"""Plot 7th-note voice-steal onset waveform before/after de-click pass."""
from __future__ import annotations

import struct
import sys
import wave
from pathlib import Path

import numpy as np

try:
    import matplotlib.pyplot as plt
except ImportError:
    import subprocess

    subprocess.check_call([sys.executable, "-m", "pip", "install", "-q", "matplotlib"])
    import matplotlib.pyplot as plt


def load_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
        data = np.array(struct.unpack(f"<{len(raw)//2}h", raw), dtype=np.float64) / 32768.0
        if wf.getnchannels() > 1:
            data = data.reshape(-1, wf.getnchannels())[:, 0]
    return data, sr


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    onset = float(sys.argv[2]) if len(sys.argv) > 2 else 1.08
    before_p = out_dir / "voice-steal-before.wav"
    after_p = out_dir / "voice-steal-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing steal wavs", file=sys.stderr)
        return 1

    b, sr = load_mono(before_p)
    a, sr2 = load_mono(after_p)
    assert sr == sr2
    i0 = int(onset * sr)
    win = int(0.035 * sr)
    t = (np.arange(win) / sr) * 1000.0

    fig, axes = plt.subplots(2, 1, figsize=(12, 5), dpi=120, sharex=True)
    axes[0].plot(t, b[i0 : i0 + win], color="#ff6b6b", linewidth=0.9, label="before (hard steal v0)")
    axes[0].set_ylabel("Amplitude")
    axes[0].set_title(f"7th-note voice steal onset @ {onset:.2f}s — trap poly chord")
    axes[0].grid(True, alpha=0.25)
    axes[0].legend(loc="upper right")

    axes[1].plot(t, a[i0 : i0 + win], color="#4ecdc4", linewidth=0.9, label="after (oldest-voice steal policy)")
    axes[1].set_xlabel("Time (ms from steal)")
    axes[1].set_ylabel("Amplitude")
    axes[1].grid(True, alpha=0.25)
    axes[1].legend(loc="upper right")
    fig.tight_layout()
    fig.savefig(out_dir / "voice-steal-onset.png")
    plt.close(fig)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())