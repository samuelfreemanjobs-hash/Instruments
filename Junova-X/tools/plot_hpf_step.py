#!/usr/bin/env python3
"""HPF mode step (off -> 220 Hz): coeff snap vs smoothed crossover."""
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


def load_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
        data = np.array(struct.unpack(f"<{len(raw)//2}h", raw), dtype=np.float64) / 32768.0
        if wf.getnchannels() > 1:
            data = data.reshape(-1, wf.getnchannels())[:, 0]
    return data, sr


def max_slew_vs_body_db(buf: np.ndarray, sr: int, onset_sec: float, win_ms: float = 1.8) -> float:
    i0 = int(onset_sec * sr)
    win = max(16, int(win_ms * 0.001 * sr))
    if i0 + win >= len(buf):
        return -120.0
    body_peak = float(np.max(np.abs(buf[i0 + win // 2 : i0 + win])))
    diff = np.abs(np.diff(buf[i0 : i0 + win]))
    return float(20.0 * math.log10(float(np.max(diff)) / (body_peak + 1e-9) + 1e-12))


def spectrum_db(seg: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    nfft = 4096
    win = np.hanning(min(len(seg), nfft))
    seg = seg[: len(win)] * win
    spec = np.abs(np.fft.rfft(seg, n=nfft))
    freqs = np.fft.rfftfreq(nfft, 1.0 / sr)
    spec_db = 20.0 * np.log10(np.maximum(spec, 1e-12))
    return freqs, spec_db


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    step_sec = float(sys.argv[2]) if len(sys.argv) > 2 else 0.5
    before_p = out_dir / "hpf-step-before.wav"
    after_p = out_dir / "hpf-step-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing hpf-step wavs", file=sys.stderr)
        return 1

    before, sr = load_mono(before_p)
    after, _ = load_mono(after_p)
    slew_b = max_slew_vs_body_db(before, sr, step_sec)
    slew_a = max_slew_vs_body_db(after, sr, step_sec)
    imp = slew_b - slew_a

    metrics_path = out_dir / "hpf-step-metrics.json"
    metrics = {
        "hpf_step_sec": step_sec,
        "max_slew_vs_body_db_before": slew_b,
        "max_slew_vs_body_db_after": slew_a,
        "slew_improvement_db": imp,
        "sr": sr,
    }
    if (out_dir / "hpf-step-metrics.txt").is_file():
        for line in (out_dir / "hpf-step-metrics.txt").read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                try:
                    metrics[k] = float(v)
                except ValueError:
                    metrics[k] = v
    metrics_path.write_text(json.dumps(metrics, indent=2) + "\n")

    i0 = int(step_sec * sr)
    win = int(0.06 * sr)
    t_ms = (np.arange(win) / sr) * 1000.0
    t0_ms = step_sec * 1000.0

    pre = int(0.012 * sr)
    post = int(0.048 * sr)
    seg_b = before[i0 - pre : i0 + post]
    seg_a = after[i0 - pre : i0 + post]
    f_b, db_b = spectrum_db(seg_b, sr)
    f_a, db_a = spectrum_db(seg_a, sr)
    n = min(len(db_b), len(db_a))
    delta = db_a[:n] - db_b[:n]
    f_use = f_b[:n]
    mask = (f_use >= 40) & (f_use <= 8000)

    fig, axes = plt.subplots(3, 1, figsize=(12, 9), dpi=130)
    axes[0].plot(t_ms + t0_ms - pre / sr * 1000.0, before[i0 - pre : i0 - pre + win], color="#ff6b6b", lw=0.9, label="Before (coeff snap)")
    axes[0].plot(t_ms + t0_ms - pre / sr * 1000.0, after[i0 - pre : i0 - pre + win], color="#4ecdc4", lw=0.9, alpha=0.85, label="After (22 ms HPF wet/dry slew)")
    axes[0].axvline(step_sec * 1000.0, color="#888", ls="--", lw=0.8)
    axes[0].set_ylabel("Amplitude")
    axes[0].set_title(f"HPF step off → 220 Hz @ {step_sec:.2f} s")
    axes[0].legend(fontsize=8)
    axes[0].grid(alpha=0.25)

    axes[1].semilogx(f_b[mask], db_b[mask], color="#ff6b6b", alpha=0.9, label="Before @ step")
    axes[1].semilogx(f_a[mask], db_a[mask], color="#4ecdc4", alpha=0.9, label="After @ step")
    axes[1].set_xlim(40, 8000)
    axes[1].set_ylabel("Magnitude (dB)")
    axes[1].set_title("Spectrum around step (±12–48 ms window)")
    axes[1].legend(fontsize=8)
    axes[1].grid(alpha=0.25, which="both")

    delta_masked = delta[mask]
    if delta_masked.size > 0 and np.max(np.abs(delta_masked)) > 0.01:
        vmax = float(np.percentile(np.abs(delta_masked), 98))
        vmax = max(vmax, 0.5)
    else:
        vmax = 1.0
    sc = axes[2].semilogx(f_use[mask], delta_masked, color="#9b59b6", lw=1.0)
    axes[2].fill_between(f_use[mask], delta_masked, 0.0, alpha=0.25, color="#9b59b6")
    axes[2].set_xlim(40, 8000)
    axes[2].set_ylim(-vmax * 1.1, vmax * 1.1)
    axes[2].set_ylabel("Δ dB (after − before)")
    axes[2].set_xlabel("Frequency (Hz)")
    smoother_txt = "smoother" if imp > 0.05 else ("neutral" if abs(imp) <= 0.05 else "rougher")
    axes[2].set_title(
        f"Spectrum delta — step slew {slew_b:.2f} dB → {slew_a:.2f} dB (Δ {imp:+.2f} dB {smoother_txt})"
    )
    axes[2].grid(alpha=0.25, which="both")
    _ = sc

    fig.tight_layout()
    fig.savefig(out_dir / "hpf-step-onset.png")
    plt.close(fig)
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())