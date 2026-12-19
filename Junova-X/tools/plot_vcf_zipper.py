#!/usr/bin/env python3
"""VCF cutoff zipper — fast (8 ms) vs elite (28 ms) smoother during 9 Hz host-style modulation."""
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


def hf_flux_db(x: np.ndarray, sr: int) -> float:
    hop, nfft = 256, 2048
    win = 0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(nfft) / (nfft - 1))
    prev = None
    flux = []
    for start in range(0, len(x) - nfft, hop):
        seg = x[start : start + nfft] * win
        spec = np.abs(np.fft.rfft(seg))
        freqs = np.fft.rfftfreq(nfft, 1.0 / sr)
        hf = spec[(freqs > 5500) & (freqs < 16000)]
        if prev is not None:
            flux.append(float(np.sum(np.abs(hf - prev))))
        prev = hf
    body = np.percentile(np.abs(x[len(x) // 4 :]), 95) + 1e-9
    return float(20.0 * np.log10((np.mean(flux) if flux else 0.0) / body + 1e-12))


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else "/opt/cursor/artifacts/junova-elite-audio")
    before_path = out_dir / "vcf-zipper-before.wav"
    after_path = out_dir / "vcf-zipper-after.wav"
    if not before_path.is_file() or not after_path.is_file():
        print("Missing vcf-zipper-*.wav", file=sys.stderr)
        return 1

    before, sr = load_mono(before_path)
    after, _ = load_mono(after_path)
    zb = hf_flux_db(before, sr)
    za = hf_flux_db(after, sr)
    metrics = {
        "hf_stft_flux_db_before": zb,
        "hf_stft_flux_db_after": za,
        "zipper_improvement_db": zb - za,
        "sr": sr,
    }
    (out_dir / "vcf-zipper-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    from matplotlib import mlab

    fig, axes = plt.subplots(2, 1, figsize=(12, 7), dpi=130, sharex=True)
    vmin, vmax = -120.0, 0.0
    for ax, data, title in (
        (axes[0], before, f"Before — 8 ms VCF smooth (HF flux {zb:.2f} dB rel)"),
        (axes[1], after, f"After — 28 ms VCF smooth (HF flux {za:.2f} dB rel, Δ {zb - za:+.2f} dB)"),
    ):
        pxx, freqs, times = mlab.specgram(data, NFFT=1024, Fs=sr, noverlap=768)
        with np.errstate(divide="ignore"):
            pxx_db = 10.0 * np.log10(pxx + 1e-12)
        im = ax.pcolormesh(times, freqs, pxx_db, shading="auto", cmap="magma", vmin=vmin, vmax=vmax)
        ax.set_ylabel("Freq (Hz)")
        ax.set_ylim(0, min(16000, sr / 2))
        ax.set_title(title)
        fig.colorbar(im, ax=ax, fraction=0.02, pad=0.01, label="dB")

    axes[1].set_xlabel("Time (s)")
    fig.suptitle("Trap filter sweep — host-modulated cutoff (9 Hz)", y=0.98)
    fig.tight_layout()
    out_png = out_dir / "vcf-zipper-spectrogram.png"
    fig.savefig(out_png)
    plt.close(fig)
    print(json.dumps(metrics, indent=2))
    print(f"Wrote {out_png}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())