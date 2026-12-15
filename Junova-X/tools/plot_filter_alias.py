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


def spectrogram_db(
    data: np.ndarray, sr: int, nfft: int = 1024, noverlap: int = 768
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    from matplotlib import mlab

    pxx, freqs, times = mlab.specgram(data, NFFT=nfft, Fs=sr, noverlap=noverlap)
    with np.errstate(divide="ignore"):
        pxx_db = 10.0 * np.log10(pxx + 1e-12)
    return pxx_db, freqs, times


def plot_spectrogram_overlay(before: np.ndarray, after: np.ndarray, sr: int, out_png: Path) -> None:
    n = min(len(before), len(after), int(sr * 2.5))
    before = before[-n:]
    after = after[-n:]

    vmin, vmax = -120.0, 0.0
    nfft, noverlap = 1024, 768

    spec_b, freqs, times = spectrogram_db(before, sr, nfft, noverlap)
    spec_a, _, _ = spectrogram_db(after, sr, nfft, noverlap)

    fig, axes = plt.subplots(2, 1, figsize=(12, 7), dpi=130, sharex=True)
    im0 = axes[0].pcolormesh(times, freqs, spec_b, shading="auto", cmap="magma", vmin=vmin, vmax=vmax)
    axes[0].set_ylabel("Freq (Hz)")
    axes[0].set_title("Before (fixed 1× filter OS @ high resonance)")
    axes[0].set_ylim(0, min(20000, sr / 2))
    cbar0 = fig.colorbar(im0, ax=axes[0], fraction=0.02, pad=0.01)
    cbar0.set_label("dB")

    im1 = axes[1].pcolormesh(times, freqs, spec_a, shading="auto", cmap="magma", vmin=vmin, vmax=vmax)
    axes[1].set_ylabel("Freq (Hz)")
    axes[1].set_xlabel("Time (s)")
    axes[1].set_title("After (adaptive 2×/4× ZDF OS)")
    axes[1].set_ylim(0, min(20000, sr / 2))
    cbar1 = fig.colorbar(im1, ax=axes[1], fraction=0.02, pad=0.01)
    cbar1.set_label("dB")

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
        "spectrogram_db_range": [-120, 0],
    }
    (out_dir / "filter-alias-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))
    plot_spectrogram_overlay(b, a, sr, out_dir / "filter-sweep-alias.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())