#!/usr/bin/env python3
"""HF aliasing proxy during resonant filter sweep (oversample A/B)."""
from __future__ import annotations

import json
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


def hf_metrics(x: np.ndarray, sr: int) -> dict:
    n = min(len(x), int(sr * 2.2))
    x = x[-n:]
    win = 0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(n) / (n - 1))
    spec = np.fft.rfft(x * win)
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    power = np.abs(spec) ** 2
    hf = float(np.sum(power[freqs > 8000.0]))
    total = float(np.sum(power)) + 1e-18
    peak = float(np.max(np.abs(x)))
    return {
        "hf_above_8k_db": 10.0 * np.log10(hf / total),
        "peak_dbfs": 20.0 * np.log10(peak + 1e-12),
        "sr": sr,
    }


def plot_spectrogram_overlay(before: np.ndarray, after: np.ndarray, sr: int, out_png: Path) -> None:
    n = min(len(before), len(after), int(sr * 2.0))
    before = before[-n:]
    after = after[-n:]
    fig, axes = plt.subplots(2, 1, figsize=(12, 6), dpi=120, sharex=True)
    for ax, data, title, color in (
        (axes[0], before, "before (fixed 1× OS)", "magma"),
        (axes[1], after, "after (adaptive 2×/4× at high resonance)", "viridis"),
    ):
        ax.specgram(data, NFFT=1024, Fs=sr, noverlap=768, cmap=color, scale="dB", vmin=-80, vmax=-10)
        ax.set_ylabel("Freq (Hz)")
        ax.set_title(title)
    axes[1].set_xlabel("Time (s)")
    fig.tight_layout()
    fig.savefig(out_png)
    plt.close(fig)


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    before_p = out_dir / "filter-sweep-before.wav"
    after_p = out_dir / "filter-sweep-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing sweep wavs", file=sys.stderr)
        return 1

    b, sr = load_mono(before_p)
    a, _ = load_mono(after_p)
    mb = hf_metrics(b, sr)
    ma = hf_metrics(a, sr)
    metrics = {
        "before": mb,
        "after": ma,
        "hf_improvement_db": mb["hf_above_8k_db"] - ma["hf_above_8k_db"],
    }
    (out_dir / "filter-alias-metrics.json").write_text(json.dumps(metrics, indent=2))
    print(json.dumps(metrics, indent=2))
    plot_spectrogram_overlay(b, a, sr, out_dir / "filter-sweep-alias.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())