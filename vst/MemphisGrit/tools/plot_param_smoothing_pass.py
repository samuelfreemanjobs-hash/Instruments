#!/usr/bin/env python3
"""Metrics + spectrum for Memphis Grit parameter-smoothing elite pass."""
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
        width = wf.getsampwidth()
    if width == 2:
        data = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    else:
        raise ValueError(f"unsupported WAV width {width}")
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
    mag_db = 20.0 * np.log10(mag + 1e-15)
    return freqs, mag_db


def band_rms_dbfs(freqs: np.ndarray, mag_db: np.ndarray, f_lo: float, f_hi: float) -> float:
    band = (freqs >= f_lo) & (freqs <= f_hi)
    if not np.any(band):
        return -120.0
    lin = 10.0 ** (mag_db[band] / 20.0)
    return 20.0 * np.log10(float(np.sqrt(np.mean(lin**2))) + 1e-15)


def click_proxy_dbfs(x: np.ndarray, sr: int) -> dict[str, float]:
    """HF energy in derivative during automation window (0.25–1.75 s)."""
    i0 = int(0.25 * sr)
    i1 = int(min(1.75 * sr, len(x)))
    seg = x[i0:i1]
    if seg.size < 4:
        return {"click_deriv_rms_dbfs": -120.0, "click_max_step_dbfs": -120.0}
    d = np.diff(seg)
    win = np.hanning(len(d))
    spec = np.fft.rfft(d * win)
    freqs = np.fft.rfftfreq(len(d), 1.0 / sr)
    mag = np.abs(spec) / (np.sum(win) * 0.5 + 1e-12)
    mag_db = 20.0 * np.log10(mag + 1e-15)
    band = (freqs >= 1200.0) & (freqs <= 12000.0)
    lin = 10.0 ** (mag_db[band] / 20.0)
    deriv_rms = 20.0 * np.log10(float(np.sqrt(np.mean(lin**2))) + 1e-15)
    max_step = 20.0 * np.log10(float(np.max(np.abs(d))) + 1e-15)
    return {"click_deriv_rms_dbfs": deriv_rms, "click_max_step_dbfs": max_step}


def alias_proxy_db(freqs: np.ndarray, mag_db: np.ndarray, fundamentals: list[float]) -> float:
    band = (freqs >= 8000.0) & (freqs <= 16000.0)
    if not np.any(band):
        return -120.0
    lin = 10.0 ** (mag_db / 20.0)
    mask = np.zeros_like(freqs, dtype=bool)
    for f0 in fundamentals:
        if f0 <= 0:
            continue
        k = 1
        while k * f0 <= freqs[-1]:
            hf = k * f0
            mask |= (freqs >= hf - 40.0) & (freqs <= hf + 40.0)
            k += 1
    alias_band = band & ~mask
    alias_lin = lin[alias_band]
    if alias_lin.size == 0:
        return -120.0
    return 20.0 * np.log10(float(np.sqrt(np.mean(alias_lin**2))) + 1e-15)


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--before", type=Path, required=True)
    p.add_argument("--after", type=Path, required=True)
    p.add_argument("--out-png", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    p.add_argument("--lofi-before", type=Path, default=None)
    p.add_argument("--lofi-after", type=Path, default=None)
    p.add_argument("--out-png-lofi", type=Path, default=None)
    args = p.parse_args()

    xb, sr = read_wav_mono(args.before)
    xa, sr2 = read_wav_mono(args.after)
    assert sr == sr2

    mb = click_proxy_dbfs(xb, sr)
    ma = click_proxy_dbfs(xa, sr)
    fb, db_b = spectrum_db(xb, sr)
    fa, db_a = spectrum_db(xa, sr)

    metrics = {
        "sample_rate_hz": sr,
        "automation_window_s": [0.25, 1.75],
        **{f"{k}_before": v for k, v in mb.items()},
        **{f"{k}_after": v for k, v in ma.items()},
    }
    for k in mb:
        metrics[f"{k}_delta_db"] = ma[k] - mb[k]

    if args.lofi_before and args.lofi_after and args.lofi_before.is_file() and args.lofi_after.is_file():
        xlb, _ = read_wav_mono(args.lofi_before)
        xla, _ = read_wav_mono(args.lofi_after)
        flb, dlb = spectrum_db(xlb, sr)
        fla, dla = spectrum_db(xla, sr)
        f0 = 540.0
        metrics["lofi_tone_hz"] = f0
        metrics["lofi_alias_8_16k_before_dbfs"] = alias_proxy_db(flb, dlb, [f0])
        metrics["lofi_alias_8_16k_after_dbfs"] = alias_proxy_db(fla, dla, [f0])
        metrics["lofi_alias_8_16k_delta_db"] = (
            metrics["lofi_alias_8_16k_after_dbfs"] - metrics["lofi_alias_8_16k_before_dbfs"]
        )
        metrics["lofi_hf_10_22_before_dbfs"] = band_rms_dbfs(flb, dlb, 10000.0, 22000.0)
        metrics["lofi_hf_10_22_after_dbfs"] = band_rms_dbfs(fla, dla, 10000.0, 22000.0)
        metrics["lofi_hf_10_22_delta_db"] = (
            metrics["lofi_hf_10_22_after_dbfs"] - metrics["lofi_hf_10_22_before_dbfs"]
        )

    if plt is not None:
        all_db = np.concatenate([db_b, db_a])
        ymin = float(np.percentile(all_db, 2))
        ymax = float(np.percentile(all_db, 99.5))
        ymin = max(ymin, ymax - 90.0)

        fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
        axes[0].plot(fb, db_b, label="before", alpha=0.85)
        axes[0].plot(fa, db_a, label="after", alpha=0.85)
        axes[0].set_ylabel("Magnitude (dB)")
        axes[0].set_xlim(20, 16000)
        axes[0].set_ylim(ymin, ymax + 3.0)
        axes[0].set_title("Parameter sweep render — mix + lo-fi ramp (220 Hz tone)")
        axes[0].legend()
        axes[0].grid(True, alpha=0.3)

        diff = db_a - db_b
        axes[1].plot(fa, diff, color="C2", label="after − before (dB)")
        axes[1].axhline(0.0, color="0.5", lw=0.8)
        axes[1].set_xlabel("Hz")
        axes[1].set_ylabel("Δ magnitude (dB)")
        axes[1].set_xlim(20, 16000)
        axes[1].set_ylim(-12.0, 12.0)
        axes[1].legend()
        axes[1].grid(True, alpha=0.3)

        fig.tight_layout()
        args.out_png.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(args.out_png, dpi=140)
        plt.close(fig)

        if args.out_png_lofi and args.lofi_before and args.lofi_after:
            xlb, _ = read_wav_mono(args.lofi_before)
            xla, _ = read_wav_mono(args.lofi_after)
            flb, dlb = spectrum_db(xlb, sr)
            fla, dla = spectrum_db(xla, sr)
            all_lofi = np.concatenate([dlb, dla])
            ymin_l = float(np.percentile(all_lofi, 2))
            ymax_l = float(np.percentile(all_lofi, 99.5))
            ymin_l = max(ymin_l, ymax_l - 90.0)
            fig2, ax2 = plt.subplots(1, 1, figsize=(10, 4))
            ax2.plot(flb, dlb, label="before", alpha=0.85)
            ax2.plot(fla, dla, label="after", alpha=0.85)
            ax2.set_xlim(200, 20000)
            ax2.set_ylim(ymin_l, ymax_l + 3.0)
            ax2.set_xlabel("Hz")
            ax2.set_ylabel("Magnitude (dB)")
            ax2.set_title("540 Hz lo-fi decimation stress — 8–16 kHz alias proxy lower is better")
            ax2.legend()
            ax2.grid(True, alpha=0.3)
            fig2.tight_layout()
            args.out_png_lofi.parent.mkdir(parents=True, exist_ok=True)
            fig2.savefig(args.out_png_lofi, dpi=140)
            plt.close(fig2)

    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())