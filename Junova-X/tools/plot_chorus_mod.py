#!/usr/bin/env python3
"""Chorus elite A/B vs #218 baseline (measurementLegacyChorus)."""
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

BEFORE_LABEL = "Before (#218: Hermite + wet 0.14 + clock 0.06)"
AFTER_LABEL = "After (pass #5: SR-aware wet/clock LP + tap-II tuning)"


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


def plot_pair(
    before_l: np.ndarray,
    before_r: np.ndarray,
    after_l: np.ndarray,
    after_r: np.ndarray,
    sr: int,
    title: str,
    out_path: Path,
) -> None:
    t = np.arange(len(before_l)) / sr
    seg = slice(int(sr * 0.4), int(sr * 2.8))
    fig, axes = plt.subplots(3, 1, figsize=(11, 10), constrained_layout=True)

    ax = axes[0]
    ax.plot(t[seg], before_l[seg], label=BEFORE_LABEL, alpha=0.8, linewidth=0.55)
    ax.plot(t[seg], after_l[seg], label=AFTER_LABEL, alpha=0.8, linewidth=0.55)
    ax.set_title(f"{title} — waveform (L)")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Amplitude")
    ax.legend(loc="upper right", fontsize=8)
    ax.grid(True, alpha=0.25)

    ax = axes[1]
    seg_f = slice(int(sr * 0.85), int(sr * 2.6))
    for label, mono, color in ((BEFORE_LABEL, before_l, "C0"), (AFTER_LABEL, after_l, "C1")):
        freqs, spec_db = spectrum_db(mono[seg_f], sr)
        ax.plot(freqs, spec_db, label=label, color=color, alpha=0.9, linewidth=0.8)
    ax.set_xlim(80, 18000)
    ax.set_ylim(-95, -5)
    ax.set_title(f"{title} — spectrum")
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.legend(fontsize=8)
    ax.grid(True, alpha=0.25)

    ax = axes[2]
    ax.plot(t[seg], before_l[seg] - before_r[seg], label="Before L−R", alpha=0.8, linewidth=0.5)
    ax.plot(t[seg], after_l[seg] - after_r[seg], label="After L−R", alpha=0.8, linewidth=0.5)
    ax.set_title(f"{title} — stereo width (L − R)")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Amplitude")
    ax.legend(fontsize=9)
    ax.grid(True, alpha=0.25)

    fig.savefig(out_path, dpi=140)
    plt.close(fig)


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    dual_before = out_dir / "chorus-i-ii-before.wav"
    dual_after = out_dir / "chorus-i-ii-after.wav"
    ii_before = out_dir / "chorus-ii-before.wav"
    ii_after = out_dir / "chorus-ii-after.wav"
    ii48_before = out_dir / "chorus-ii-48k-before.wav"
    ii48_after = out_dir / "chorus-ii-48k-after.wav"
    ii96_before = out_dir / "chorus-ii-96k-before.wav"
    ii96_after = out_dir / "chorus-ii-96k-after.wav"
    for p in (dual_before, dual_after, ii_before, ii_after):
        if not p.is_file():
            print("missing", p, file=sys.stderr)
            return 1

    note = 57
    lb, rb, sr = load_stereo(dual_before)
    la, ra, _ = load_stereo(dual_after)
    lb2, rb2, _ = load_stereo(ii_before)
    la2, ra2, _ = load_stereo(ii_after)

    metrics: dict = {
        "baseline": "pr218_measurementLegacyChorus",
        "baseline_detail": "Hermite, wet_lpf=0.14, clock_lpf=0.06, shared_dual_tap",
        "midi_note": note,
        "chorus_ii_44k1_hz": 44100,
        "chorus_i_ii_44k1": {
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
        },
        "chorus_ii_44k1_parity": {
            "mod_sideband_5_5_10k_db": {
                "before": band_vs_fund_db(lb2, sr, note, 5500.0, 10000.0),
                "after": band_vs_fund_db(la2, sr, note, 5500.0, 10000.0),
            },
        },
        "peak_ceiling_dbfs": -0.5,
    }
    metrics["chorus_i_ii_44k1"]["mod_sideband_5_5_10k_db"]["improvement"] = (
        metrics["chorus_i_ii_44k1"]["mod_sideband_5_5_10k_db"]["before"]
        - metrics["chorus_i_ii_44k1"]["mod_sideband_5_5_10k_db"]["after"]
    )
    if ii48_before.is_file() and ii48_after.is_file():
        b48l, b48r, sr48 = load_stereo(ii48_before)
        a48l, a48r, _ = load_stereo(ii48_after)
        metrics["chorus_ii_48k_hz"] = int(sr48)
        metrics["chorus_ii_48k"] = {
            "mod_sideband_5_5_10k_db": {
                "before": band_vs_fund_db(b48l, sr48, note, 5500.0, 10000.0),
                "after": band_vs_fund_db(a48l, sr48, note, 5500.0, 10000.0),
            },
        }
        metrics["chorus_ii_48k"]["mod_sideband_5_5_10k_db"]["improvement"] = (
            metrics["chorus_ii_48k"]["mod_sideband_5_5_10k_db"]["before"]
            - metrics["chorus_ii_48k"]["mod_sideband_5_5_10k_db"]["after"]
        )
        plot_pair(
            b48l, b48r, a48l, a48r, sr48, "Chorus II @ 48 kHz", out_dir / "chorus-ii-48k-spectrum.png"
        )
    if ii96_before.is_file() and ii96_after.is_file():
        b96l, b96r, sr96 = load_stereo(ii96_before)
        a96l, a96r, _ = load_stereo(ii96_after)
        metrics["chorus_ii_96k_hz"] = int(sr96)
        metrics["chorus_ii_96k"] = {
            "mod_sideband_5_5_12k_db": {
                "before": band_vs_fund_db(b96l, sr96, note, 5500.0, 12000.0),
                "after": band_vs_fund_db(a96l, sr96, note, 5500.0, 12000.0),
            },
        }
        metrics["chorus_ii_96k"]["mod_sideband_5_5_12k_db"]["improvement"] = (
            metrics["chorus_ii_96k"]["mod_sideband_5_5_12k_db"]["before"]
            - metrics["chorus_ii_96k"]["mod_sideband_5_5_12k_db"]["after"]
        )
        plot_pair(b96l, b96r, a96l, a96r, sr96, "Chorus II @ 96 kHz", out_dir / "chorus-ii-96k-spectrum.png")

    txt_path = out_dir / "chorus-mod-metrics.txt"
    if txt_path.is_file():
        for line in txt_path.read_text().splitlines():
            if "=" in line and line.startswith("cpu_"):
                k, v = line.split("=", 1)
                try:
                    metrics[k] = float(v)
                except ValueError:
                    metrics[k] = v

    (out_dir / "chorus-mod-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    plot_pair(lb, rb, la, ra, sr, "Chorus I+II @ 44.1 kHz (ab03)", out_dir / "chorus-mod-spectrum.png")
    plot_pair(lb2, rb2, la2, ra2, sr, "Chorus II @ 44.1 kHz parity check", out_dir / "chorus-ii-44k-parity.png")

    print("wrote", out_dir / "chorus-mod-spectrum.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())