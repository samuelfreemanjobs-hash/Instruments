#!/usr/bin/env python3
"""Metrics + spectrum for Memphis Grit per-sample wet-path parameter pass."""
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


def automation_zipper_proxy(x: np.ndarray, sr: int, host_block: int = 64) -> dict[str, float]:
    i0, i1 = int(0.25 * sr), int(min(1.75 * sr, len(x)))
    seg = x[i0:i1]
    if seg.size < 4:
        return {
            "drive_sweep_deriv_rms_dbfs": -120.0,
            "drive_sweep_max_step_dbfs": -120.0,
            "drive_sweep_block_edge_max_dbfs": -120.0,
            "drive_sweep_block_edge_rms_dbfs": -120.0,
        }
    d = np.diff(seg)
    win = np.hanning(len(d))
    spec = np.fft.rfft(d * win)
    freqs = np.fft.rfftfreq(len(d), 1.0 / sr)
    mag_db = 20.0 * np.log10(np.abs(spec) / (np.sum(win) * 0.5 + 1e-12) + 1e-15)
    band = (freqs >= 900.0) & (freqs <= 12000.0)
    lin = 10.0 ** (mag_db[band] / 20.0)
    out = {
        "drive_sweep_deriv_rms_dbfs": 20.0 * np.log10(float(np.sqrt(np.mean(lin**2))) + 1e-15),
        "drive_sweep_max_step_dbfs": 20.0 * np.log10(float(np.max(np.abs(d))) + 1e-15),
    }
    if host_block > 1 and len(seg) > host_block:
        idx = np.arange(host_block, len(seg), host_block)
        steps = np.abs(seg[idx] - seg[idx - 1])
        out["drive_sweep_block_edge_max_dbfs"] = 20.0 * np.log10(float(np.max(steps)) + 1e-15)
        out["drive_sweep_block_edge_rms_dbfs"] = 20.0 * np.log10(
            float(np.sqrt(np.mean(steps**2))) + 1e-15
        )
    else:
        out["drive_sweep_block_edge_max_dbfs"] = -120.0
        out["drive_sweep_block_edge_rms_dbfs"] = -120.0
    return out


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--drive-before", type=Path, required=True)
    p.add_argument("--drive-after", type=Path, required=True)
    p.add_argument("--out-png", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    args = p.parse_args()

    before, sr = read_wav_mono(args.drive_before)
    after, sr2 = read_wav_mono(args.drive_after)
    assert sr == sr2

    fb, mag_b = spectrum_db(before, sr)
    fa, mag_a = spectrum_db(after, sr)

    metrics = {
        "sample_rate": sr,
        "before": automation_zipper_proxy(before, sr),
        "after": automation_zipper_proxy(after, sr),
    }
    b_rms = metrics["before"]["drive_sweep_deriv_rms_dbfs"]
    a_rms = metrics["after"]["drive_sweep_deriv_rms_dbfs"]
    metrics["delta_deriv_rms_db"] = a_rms - b_rms
    b_edge = metrics["before"]["drive_sweep_block_edge_max_dbfs"]
    a_edge = metrics["after"]["drive_sweep_block_edge_max_dbfs"]
    metrics["delta_block_edge_max_db"] = a_edge - b_edge

    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")

    if plt is not None:
        fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
        axes[0].plot(fb, mag_b, label="before", alpha=0.85)
        axes[0].plot(fa, mag_a, label="after", alpha=0.85)
        axes[0].set_ylabel("Magnitude (dB)")
        axes[0].set_title("Memphis Grit elite pass 4 — drive automation stress (220 Hz, drive ramp)")
        axes[0].legend(loc="upper right")
        axes[0].set_xlim(20, sr * 0.5)
        axes[0].grid(True, alpha=0.3)
        delta = mag_a - np.interp(fa, fb, mag_b)
        axes[1].plot(fa, delta, color="tab:purple")
        axes[1].set_ylabel("Δ dB (after − before)")
        axes[1].set_xlabel("Frequency (Hz)")
        axes[1].grid(True, alpha=0.3)
        fig.tight_layout()
        args.out_png.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(args.out_png, dpi=140)
        plt.close(fig)

    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())