#!/usr/bin/env python3
"""Offline FFT / alias metrics for Memphis Grit elite pass evidence."""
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


def folded_alias_peak_db(
    freqs: np.ndarray, mag_db: np.ndarray, f0: float, sr: float, n_min: int = 7, n_max: int = 12
) -> float:
    """Peak magnitude near folded high harmonics of f0 (anti-aliased sat should lower these)."""
    peaks: list[float] = []
    for n in range(n_min, n_max + 1):
        hf = n * f0
        if hf <= sr * 0.5:
            continue
        alias_f = abs(sr - hf) if hf < sr else abs(hf % sr - sr)
        if alias_f < 8000 or alias_f > 22000:
            continue
        idx = np.argmin(np.abs(freqs - alias_f))
        lo = max(0, idx - 2)
        hi = min(len(mag_db), idx + 3)
        peaks.append(float(np.max(mag_db[lo:hi])))
    if not peaks:
        return -120.0
    return float(np.max(peaks))


def harmonic_residual_db(freqs: np.ndarray, mag_db: np.ndarray, f0: float) -> float:
    """RMS of spectrum with harmonic comb notches (±12 Hz) removed — alias + intermod proxy."""
    lin = 10.0 ** (mag_db / 20.0)
    mask = np.zeros_like(freqs, dtype=bool)
    k = 1
    while k * f0 <= freqs[-1]:
        hf = k * f0
        mask |= (freqs >= hf - 12.0) & (freqs <= hf + 12.0)
        k += 1
    residual = lin[~mask & (freqs >= 200.0)]
    if residual.size == 0:
        return -120.0
    return 20.0 * np.log10(float(np.sqrt(np.mean(residual**2))) + 1e-15)


def alias_proxy_db(freqs: np.ndarray, mag_db: np.ndarray, fundamentals: list[float]) -> float:
    """Energy in 8–16 kHz not explained by ±50 Hz around harmonics of fundamentals."""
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
    rms = float(np.sqrt(np.mean(alias_lin**2)))
    return 20.0 * np.log10(rms + 1e-15)


def plot_pair(
    before: Path,
    after: Path,
    out_png: Path,
    fundamentals: list[float],
    tone1k_before: Path | None = None,
    tone1k_after: Path | None = None,
) -> dict:
    xb, sr_b = read_wav_mono(before)
    xa, sr_a = read_wav_mono(after)
    assert sr_b == sr_a
    fb, db_b = spectrum_db(xb, sr_b)
    fa, db_a = spectrum_db(xa, sr_a)

    metrics = {
        "sample_rate_hz": sr_b,
        "hf_10_22_before_dbfs": band_rms_dbfs(fb, db_b, 10000.0, 22000.0),
        "hf_10_22_after_dbfs": band_rms_dbfs(fa, db_a, 10000.0, 22000.0),
        "alias_8_16k_proxy_before_dbfs": alias_proxy_db(fb, db_b, fundamentals),
        "alias_8_16k_proxy_after_dbfs": alias_proxy_db(fa, db_a, fundamentals),
        "fundamentals_hz": fundamentals,
    }
    metrics["hf_10_22_delta_db"] = metrics["hf_10_22_after_dbfs"] - metrics["hf_10_22_before_dbfs"]
    metrics["alias_8_16k_proxy_delta_db"] = (
        metrics["alias_8_16k_proxy_after_dbfs"] - metrics["alias_8_16k_proxy_before_dbfs"]
    )

    if tone1k_before and tone1k_after and tone1k_before.is_file() and tone1k_after.is_file():
        xtb, _ = read_wav_mono(tone1k_before)
        xta, _ = read_wav_mono(tone1k_after)
        ftb, dbtb = spectrum_db(xtb, sr_b)
        fta, dbta = spectrum_db(xta, sr_a)
        f0 = 3500.0
        metrics["drive_tone_hz"] = f0
        metrics["drive_hf_residual_before_dbfs"] = harmonic_residual_db(ftb, dbtb, f0)
        metrics["drive_hf_residual_after_dbfs"] = harmonic_residual_db(fta, dbta, f0)
        metrics["drive_hf_residual_before_dbfs_legacy_key"] = metrics["drive_hf_residual_before_dbfs"]
        metrics["drive_1k_residual_before_dbfs"] = metrics["drive_hf_residual_before_dbfs"]
        metrics["drive_1k_residual_after_dbfs"] = metrics["drive_hf_residual_after_dbfs"]
        metrics["drive_hf_residual_delta_db"] = (
            metrics["drive_hf_residual_after_dbfs"] - metrics["drive_hf_residual_before_dbfs"]
        )
        metrics["drive_folded_alias_peak_before_dbfs"] = folded_alias_peak_db(ftb, dbtb, f0, float(sr_b))
        metrics["drive_folded_alias_peak_after_dbfs"] = folded_alias_peak_db(fta, dbta, f0, float(sr_b))
        metrics["drive_folded_alias_peak_delta_db"] = (
            metrics["drive_folded_alias_peak_after_dbfs"]
            - metrics["drive_folded_alias_peak_before_dbfs"]
        )
        metrics["drive_1k_residual_delta_db"] = metrics["drive_hf_residual_delta_db"]

    if plt is None:
        return metrics

    fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
    axes[0].plot(fb, db_b, label="before", alpha=0.85)
    axes[0].plot(fa, db_a, label="after", alpha=0.85)
    axes[0].set_ylabel("Magnitude (dB)")
    axes[0].set_xlim(20, 20000)
    axes[0].set_title("Memphis Grit elite pass — phonk stress render spectrum")
    axes[0].legend()
    axes[0].grid(True, alpha=0.3)

    zoom = (fb >= 6000) & (fb <= 20000)
    axes[1].plot(fb[zoom], db_b[zoom], label="before", alpha=0.85)
    axes[1].plot(fa[zoom], db_a[zoom], label="after", alpha=0.85)
    axes[1].set_xlabel("Hz")
    axes[1].set_ylabel("Magnitude (dB)")
    axes[1].legend()
    axes[1].grid(True, alpha=0.3)

    fig.tight_layout()
    out_png.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_png, dpi=140)
    plt.close(fig)
    return metrics


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--before", type=Path, required=True)
    p.add_argument("--after", type=Path, required=True)
    p.add_argument("--out-png", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    p.add_argument("--tone-1k-before", type=Path, default=None)
    p.add_argument("--tone-1k-after", type=Path, default=None)
    p.add_argument("--out-png-1k", type=Path, default=None)
    args = p.parse_args()

    fundamentals = [55.0, 540.0, 800.0]
    metrics = plot_pair(
        args.before,
        args.after,
        args.out_png,
        fundamentals,
        args.tone_1k_before,
        args.tone_1k_after,
    )

    if args.out_png_1k and args.tone_1k_before and args.tone_1k_after:
        xtb, sr = read_wav_mono(args.tone_1k_before)
        xta, _ = read_wav_mono(args.tone_1k_after)
        ftb, dbtb = spectrum_db(xtb, sr)
        fta, dbta = spectrum_db(xta, sr)
        if plt is not None:
            fig, ax = plt.subplots(1, 1, figsize=(10, 4))
            ax.plot(ftb, dbtb, label="before", alpha=0.85)
            ax.plot(fta, dbta, label="after", alpha=0.85)
            ax.set_xlim(500, 20000)
            ax.set_xlabel("Hz")
            ax.set_ylabel("Magnitude (dB)")
            ax.set_title("1 kHz drive stress — harmonic residual lower = less fold-back alias")
            ax.legend()
            ax.grid(True, alpha=0.3)
            fig.tight_layout()
            args.out_png_1k.parent.mkdir(parents=True, exist_ok=True)
            fig.savefig(args.out_png_1k, dpi=140)
            plt.close(fig)
    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())