#!/usr/bin/env python3
"""Metrics + spectrum for Memphis Grit sample-hold crossfade elite pass."""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import numpy as np

try:
    import matplotlib.pyplot as plt
except ImportError:
    plt = None


def read_wav_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        nch = wf.getnchannels()
        n = wf.getnframes()
        raw = wf.readframes(n)
    data = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    if nch > 1:
        data = data.reshape(-1, nch)[:, 0]
    return data, sr


def spectrum_db(x: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = min(len(x), sr * 2)
    x = x[:n]
    win = np.hanning(len(x))
    spec = np.fft.rfft(x * win)
    freqs = np.fft.rfftfreq(len(x), 1.0 / sr)
    mag = np.abs(spec) / (np.sum(win) * 0.5 + 1e-12)
    return freqs, 20.0 * np.log10(mag + 1e-15)


def hold_edge_proxy(x: np.ndarray, sr: int) -> dict[str, float]:
    """HF energy in sample-to-sample derivative (hold edges)."""
    n = min(len(x), sr * 3)
    d = np.diff(x[:n])
    win = np.hanning(len(d))
    spec = np.fft.rfft(d * win)
    freqs = np.fft.rfftfreq(len(d), 1.0 / sr)
    mag_db = 20.0 * np.log10(np.abs(spec) / (np.sum(win) * 0.5 + 1e-12) + 1e-15)
    out: dict[str, float] = {}
    for flo, fhi, key in (
        (2500.0, 12000.0, "hold_edge_hf_deriv_rms_dbfs"),
        (8000.0, 16000.0, "hold_edge_air_deriv_rms_dbfs"),
    ):
        band = (freqs >= flo) & (freqs <= fhi)
        lin = 10.0 ** (mag_db[band] / 20.0)
        out[key] = 20.0 * np.log10(float(np.sqrt(np.mean(lin**2))) + 1e-15)
    max_step = float(np.max(np.abs(d)))
    out["hold_max_step_dbfs"] = 20.0 * np.log10(max_step + 1e-15)
    return out


def click_proxy_automation(x: np.ndarray, sr: int) -> dict[str, float]:
    i0, i1 = int(0.25 * sr), int(min(1.75 * sr, len(x)))
    seg = x[i0:i1]
    d = np.diff(seg)
    win = np.hanning(len(d))
    spec = np.fft.rfft(d * win)
    freqs = np.fft.rfftfreq(len(d), 1.0 / sr)
    mag_db = 20.0 * np.log10(np.abs(spec) / (np.sum(win) * 0.5 + 1e-12) + 1e-15)
    band = (freqs >= 1200.0) & (freqs <= 12000.0)
    lin = 10.0 ** (mag_db[band] / 20.0)
    return {
        "lofi_sweep_click_deriv_rms_dbfs": 20.0
        * np.log10(float(np.sqrt(np.mean(lin**2))) + 1e-15),
        "lofi_sweep_click_max_step_dbfs": 20.0 * np.log10(float(np.max(np.abs(d))) + 1e-15),
    }


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--lofi-tone-before", type=Path, required=True)
    p.add_argument("--lofi-tone-after", type=Path, required=True)
    p.add_argument("--lofi-sweep-before", type=Path, required=True)
    p.add_argument("--lofi-sweep-after", type=Path, required=True)
    p.add_argument("--out-png", type=Path, required=True)
    p.add_argument("--out-png-sweep", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    args = p.parse_args()

    xb, sr = read_wav_mono(args.lofi_tone_before)
    xa, sr2 = read_wav_mono(args.lofi_tone_after)
    assert sr == sr2
    hb = hold_edge_proxy(xb, sr)
    ha = hold_edge_proxy(xa, sr)

    xsb, _ = read_wav_mono(args.lofi_sweep_before)
    xsa, _ = read_wav_mono(args.lofi_sweep_after)
    sb = click_proxy_automation(xsb, sr)
    sa = click_proxy_automation(xsa, sr)

    metrics = {
        "sample_rate_hz": sr,
        "lofi_tone_hz": 540.0,
        **{f"{k}_before": v for k, v in hb.items()},
        **{f"{k}_after": v for k, v in ha.items()},
        **{f"{k}_before": v for k, v in sb.items()},
        **{f"{k}_after": v for k, v in sa.items()},
    }
    for k in hb:
        metrics[f"{k}_delta_db"] = ha[k] - hb[k]
    for k in sb:
        metrics[f"{k}_delta_db"] = sa[k] - sb[k]

    if plt is not None:
        fb, db_b = spectrum_db(xb, sr)
        fa, db_a = spectrum_db(xa, sr)
        all_db = np.concatenate([db_b, db_a])
        ymin = max(float(np.percentile(all_db, 2)), float(np.percentile(all_db, 99.5)) - 90.0)
        ymax = float(np.percentile(all_db, 99.5)) + 3.0

        fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
        axes[0].plot(fb, db_b, label="before (hard hold edges)", alpha=0.85)
        axes[0].plot(fa, db_a, label="after (4-sample hold xfade)", alpha=0.85)
        axes[0].set_xlim(200, 20000)
        axes[0].set_ylim(ymin, ymax)
        axes[0].set_ylabel("Magnitude (dB)")
        axes[0].set_title("540 Hz lo-fi decimation stress — stationary hold edges")
        axes[0].legend()
        axes[0].grid(True, alpha=0.3)

        axes[1].plot(fa, db_a - db_b, color="C2", label="after − before (dB)")
        axes[1].axhline(0.0, color="0.5", lw=0.8)
        axes[1].set_xlim(200, 20000)
        axes[1].set_ylim(-8.0, 8.0)
        axes[1].set_xlabel("Hz")
        axes[1].set_ylabel("Δ magnitude (dB)")
        axes[1].legend()
        axes[1].grid(True, alpha=0.3)
        fig.tight_layout()
        args.out_png.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(args.out_png, dpi=140)
        plt.close(fig)

        fsb, dsb = spectrum_db(xsb, sr)
        fsa, dsa = spectrum_db(xsa, sr)
        all_s = np.concatenate([dsb, dsa])
        ymin_s = max(float(np.percentile(all_s, 2)), float(np.percentile(all_s, 99.5)) - 90.0)
        ymax_s = float(np.percentile(all_s, 99.5)) + 3.0
        fig2, ax = plt.subplots(1, 1, figsize=(10, 4))
        ax.plot(fsb, dsb, label="before", alpha=0.85)
        ax.plot(fsa, dsa, label="after", alpha=0.85)
        ax.set_xlim(20, 16000)
        ax.set_ylim(ymin_s, ymax_s)
        ax.set_title("Lo-fi automation sweep (220 Hz bass, 64-sample ramps)")
        ax.set_xlabel("Hz")
        ax.set_ylabel("Magnitude (dB)")
        ax.legend()
        ax.grid(True, alpha=0.3)
        fig2.tight_layout()
        args.out_png_sweep.parent.mkdir(parents=True, exist_ok=True)
        fig2.savefig(args.out_png_sweep, dpi=140)
        plt.close(fig2)

    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())