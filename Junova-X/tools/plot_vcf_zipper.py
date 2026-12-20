#!/usr/bin/env python3
"""VCF cutoff zipper — block snap vs 8 ms + ladder slew vs 28 ms slow (9 Hz host mod)."""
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


def sweep_crest_centroid_hz(x: np.ndarray, sr: int, mod_hz: float = 9.0) -> float:
    hop, nfft = 128, 2048
    win = 0.5 - 0.5 * np.cos(2.0 * np.pi * np.arange(nfft) / (nfft - 1))
    weighted = 0.0
    mag_sum = 0.0
    start0 = int(sr * 0.25)
    two_pi_mod = 2.0 * np.pi * mod_hz
    for start in range(start0, len(x) - nfft, hop):
        t_center = (start + nfft * 0.5) / sr
        if np.sin(two_pi_mod * t_center) < 0.9:
            continue
        seg = x[start : start + nfft] * win
        spec = np.abs(np.fft.rfft(seg)) ** 2
        freqs = np.fft.rfftfreq(nfft, 1.0 / sr)
        mask = (freqs >= 4200) & (freqs <= 11500)
        f = freqs[mask]
        m = spec[mask]
        weighted += float(np.sum(f * m))
        mag_sum += float(np.sum(m))
    return float(weighted / mag_sum) if mag_sum > 1e-20 else 0.0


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
    slow_path = out_dir / "vcf-zipper-slow-28ms.wav"
    if not before_path.is_file() or not after_path.is_file():
        print("Missing vcf-zipper-*.wav", file=sys.stderr)
        return 1

    before, sr = load_mono(before_path)
    after, _ = load_mono(after_path)
    slow = load_mono(slow_path)[0] if slow_path.is_file() else None
    zb = hf_flux_db(before, sr)
    za = hf_flux_db(after, sr)
    pb = sweep_crest_centroid_hz(before, sr)
    pa = sweep_crest_centroid_hz(after, sr)
    ps = sweep_crest_centroid_hz(slow, sr) if slow is not None else 0.0
    metrics = {
        "hf_stft_flux_db_before": zb,
        "hf_stft_flux_db_after": za,
        "zipper_improvement_db": zb - za,
        "sweep_peak_hz_before": pb,
        "sweep_peak_hz_after": pa,
        "sweep_peak_hz_slow_28ms": ps,
        "vcf_smooth_sec": 0.008,
        "sr": sr,
    }
    (out_dir / "vcf-zipper-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    from matplotlib import mlab

    panels = [
        (before, f"Before — param+coeff snap (flux {zb:.2f} dB, crest {pb:.0f} Hz)"),
        (after, f"After — 8 ms + ladder slew (flux {za:.2f} dB, crest {pa:.0f} Hz, Δ {zb - za:+.2f} dB)"),
    ]
    if slow is not None:
        panels.append(
            (slow, f"Reference — 28 ms smooth only (crest {ps:.0f} Hz vs ship {pa:.0f} Hz)"),
        )
    fig, axes = plt.subplots(len(panels), 1, figsize=(12, 3.5 * len(panels)), dpi=130, sharex=True)
    if len(panels) == 1:
        axes = [axes]
    vmin, vmax = -120.0, 0.0
    for ax, (data, title) in zip(axes, panels, strict=True):
        pxx, freqs, times = mlab.specgram(data, NFFT=1024, Fs=sr, noverlap=768)
        with np.errstate(divide="ignore"):
            pxx_db = 10.0 * np.log10(pxx + 1e-12)
        im = ax.pcolormesh(times, freqs, pxx_db, shading="auto", cmap="magma", vmin=vmin, vmax=vmax)
        ax.set_ylabel("Freq (Hz)")
        ax.set_ylim(0, min(16000, sr / 2))
        ax.set_title(title)
        fig.colorbar(im, ax=ax, fraction=0.02, pad=0.01, label="dB")

    axes[-1].set_xlabel("Time (s)")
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