#!/usr/bin/env python3
"""Metrics + spectrum for Memphis Grit elite pass 6 — quantize imaging / SR coherence."""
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
    x = x[-n:]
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


def lofi_metrics(path: Path, label: str) -> dict[str, float]:
    x, sr = read_wav_mono(path)
    f, db = spectrum_db(x, sr)
    f0 = 540.0
    return {
        f"{label}_sample_rate_hz": sr,
        f"{label}_lofi_alias_8_16k_dbfs": alias_proxy_db(f, db, [f0]),
        f"{label}_hf_10_22_dbfs": band_rms_dbfs(f, db, 10000.0, 22000.0),
    }


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--lofi-before", type=Path, required=True)
    p.add_argument("--lofi-after", type=Path, required=True)
    p.add_argument("--out-png-lofi", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    p.add_argument("--sr-before", type=Path, nargs="*", default=[], help="extra lo-fi WAVs before @ other SR")
    p.add_argument("--sr-after", type=Path, nargs="*", default=[], help="matching after WAVs")
    args = p.parse_args()

    metrics: dict[str, float | int] = {}
    metrics.update(lofi_metrics(args.lofi_before, "before"))
    metrics.update(lofi_metrics(args.lofi_after, "after"))
    metrics["lofi_alias_8_16k_delta_db"] = float(
        metrics["after_lofi_alias_8_16k_dbfs"] - metrics["before_lofi_alias_8_16k_dbfs"]
    )
    metrics["hf_10_22_delta_db"] = float(metrics["after_hf_10_22_dbfs"] - metrics["before_hf_10_22_dbfs"])

    for i, (pb, pa) in enumerate(zip(args.sr_before, args.sr_after)):
        b = lofi_metrics(pb, f"sr{i}_before")
        a = lofi_metrics(pa, f"sr{i}_after")
        metrics.update(b)
        metrics.update(a)
        b_alias = b[f"sr{i}_before_lofi_alias_8_16k_dbfs"]
        a_alias = a[f"sr{i}_after_lofi_alias_8_16k_dbfs"]
        metrics[f"sr{i}_alias_delta_db"] = float(a_alias - b_alias)

    if plt is not None:
        xlb, srb = read_wav_mono(args.lofi_before)
        xla, sra = read_wav_mono(args.lofi_after)
        if srb != sra:
            raise ValueError(f"before/after sample rate mismatch ({srb} vs {sra})")
        flb, dlb = spectrum_db(xlb, srb)
        fla, dla = spectrum_db(xla, sra)
        all_lofi = np.concatenate([dlb, dla])
        ymin_l = float(np.percentile(all_lofi, 2))
        ymax_l = float(np.percentile(all_lofi, 99.5))
        ymin_l = max(ymin_l, ymax_l - 90.0)
        fig, ax = plt.subplots(1, 1, figsize=(10, 4.5))
        ax.plot(flb, dlb, label="before (1-pole + block quantize)", alpha=0.85)
        ax.plot(fla, dla, label="after (biquad + 2× TPDF crush)", alpha=0.85)
        ax.set_xlim(200, 20000)
        ax.set_ylim(ymin_l, ymax_l + 3.0)
        ax.set_xlabel("Hz")
        ax.set_ylabel("Magnitude (dB)")
        ax.set_title("Memphis Grit elite pass 6 — 540 Hz lo-fi quantize imaging @ 48 kHz")
        ax.legend()
        ax.grid(True, alpha=0.3)
        fig.tight_layout()
        args.out_png_lofi.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(args.out_png_lofi, dpi=140)
        plt.close(fig)

    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())