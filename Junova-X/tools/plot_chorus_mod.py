#!/usr/bin/env python3
"""Chorus II (ab03): linear BBD taps vs Hermite + band-limited wet path."""
from __future__ import annotations

import json
import math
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


def load_stereo(path: Path) -> tuple[np.ndarray, np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        ch = wf.getnchannels()
        raw = wf.readframes(wf.getnframes())
        data = np.array(struct.unpack(f"<{len(raw)//2}h", raw), dtype=np.float64) / 32768.0
        if ch == 1:
            return data, data, sr
        data = data.reshape(-1, ch)
        return data[:, 0], data[:, 1], sr


def spectrum_db(seg: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    nfft = 16384
    seg = seg[: min(len(seg), nfft)]
    win = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * win, n=nfft))
    freqs = np.fft.rfftfreq(nfft, 1.0 / sr)
    return freqs, 20.0 * np.log10(np.maximum(spec, 1e-12))


def band_vs_fund_db(l: np.ndarray, sr: int, note: int, lo: float, hi: float) -> float:
    fund = 440.0 * (2.0 ** ((note - 69) / 12.0))
    seg = l[int(sr * 0.85) : int(sr * 2.6)]
    freqs, spec_db = spectrum_db(seg, sr)
    spec_lin = 10.0 ** (spec_db / 20.0)
    fi = int(np.argmin(np.abs(freqs - fund)))
    fund_e = spec_lin[fi] ** 2
    m = (freqs >= lo) & (freqs < hi)
    band_e = float(np.sum(spec_lin[m] ** 2))
    return float(10.0 * math.log10(band_e / (fund_e + 1e-20) + 1e-12))


def stereo_width_db(l: np.ndarray, r: np.ndarray, sr: int) -> float:
    seg_l = l[int(sr * 0.9) : int(sr * 2.4)]
    seg_r = r[int(sr * 0.9) : int(sr * 2.4)]
    mid = 0.5 * (seg_l + seg_r)
    side = 0.5 * (seg_l - seg_r)
    side_rms = float(np.sqrt(np.mean(side**2)))
    mid_rms = float(np.sqrt(np.mean(mid**2)))
    return float(20.0 * math.log10(side_rms / (mid_rms + 1e-9) + 1e-12))


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    before_p = out_dir / "chorus-ii-before.wav"
    after_p = out_dir / "chorus-ii-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing chorus-ii wavs", file=sys.stderr)
        return 1

    lb, rb, sr = load_stereo(before_p)
    la, ra, _ = load_stereo(after_p)
    note = 57

    metrics = {
        "fixture": "ab03-chorus-ii",
        "midi_note": note,
        "sr": sr,
        "mod_sideband_5_5_10k_db": {
            "before": band_vs_fund_db(lb, sr, note, 5500.0, 10000.0),
            "after": band_vs_fund_db(la, sr, note, 5500.0, 10000.0),
        },
        "mod_sideband_10_16k_db": {
            "before": band_vs_fund_db(lb, sr, note, 10000.0, 16000.0),
            "after": band_vs_fund_db(la, sr, note, 10000.0, 16000.0),
        },
        "stereo_width_db": {
            "before": stereo_width_db(lb, rb, sr),
            "after": stereo_width_db(la, ra, sr),
        },
        "peak_ceiling_dbfs": -0.5,
    }
    metrics["mod_sideband_5_5_10k_db"]["improvement"] = (
        metrics["mod_sideband_5_5_10k_db"]["before"] - metrics["mod_sideband_5_5_10k_db"]["after"]
    )
    (out_dir / "chorus-mod-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    t = np.arange(len(lb)) / sr
    seg = slice(int(sr * 0.4), int(sr * 2.8))

    fig, axes = plt.subplots(3, 1, figsize=(11, 10), constrained_layout=True)

    ax = axes[0]
    ax.plot(t[seg], lb[seg], label="Before (linear taps)", alpha=0.85, linewidth=0.6)
    ax.plot(t[seg], la[seg], label="After (Hermite + BBD LP)", alpha=0.85, linewidth=0.6)
    ax.set_title("Chorus II — mono sum waveform")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Amplitude")
    ax.legend(loc="upper right")
    ax.grid(True, alpha=0.25)

    ax = axes[1]
    for label, mono, color in (("Before", lb, "C0"), ("After", la, "C1")):
        freqs, spec_db = spectrum_db(mono[int(sr * 0.85) : int(sr * 2.6)], sr)
        ax.plot(freqs, spec_db, label=label, color=color, alpha=0.9, linewidth=0.8)
    ax.set_xlim(80, 18000)
    ax.set_ylim(-90, 0)
    ax.set_title("Spectrum (steady hold)")
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.legend()
    ax.grid(True, alpha=0.25)

    ax = axes[2]
    ax.plot(t[seg], lb[seg] - rb[seg], label="Before L−R", alpha=0.8, linewidth=0.5)
    ax.plot(t[seg], la[seg] - ra[seg], label="After L−R", alpha=0.8, linewidth=0.5)
    ax.set_title("Stereo width proxy (L − R)")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Amplitude")
    ax.legend()
    ax.grid(True, alpha=0.25)

    fig.savefig(out_dir / "chorus-mod-spectrum.png", dpi=140)
    plt.close(fig)

    print("wrote", out_dir / "chorus-mod-spectrum.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())