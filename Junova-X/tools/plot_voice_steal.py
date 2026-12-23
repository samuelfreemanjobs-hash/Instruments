#!/usr/bin/env python3
"""Plot 7th-note voice-steal: #159 regression vs fixed steal policy + slew zoom."""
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


def max_slew_vs_body_db(buf: np.ndarray, sr: int, onset_sec: float, win_ms: float = 6.0) -> float:
    i0 = int(onset_sec * sr)
    win = max(16, int(win_ms * 0.001 * sr))
    if i0 + win >= len(buf):
        return -120.0
    body_peak = float(np.max(np.abs(buf[i0 + win // 2 : i0 + win])))
    diff = np.abs(np.diff(buf[i0 : i0 + win]))
    max_diff = float(np.max(diff))
    return 20.0 * math.log10(max_diff / (body_peak + 1e-9) + 1e-12)


def slew_series_db(buf: np.ndarray, sr: int, onset_sec: float, win_ms: float) -> tuple[np.ndarray, np.ndarray]:
    i0 = int(onset_sec * sr)
    win = max(16, int(win_ms * 0.001 * sr))
    segment = buf[i0 : i0 + win]
    diff = np.abs(np.diff(segment))
    body_peak = float(np.max(np.abs(segment[win // 3 :])))
    slew_db = 20.0 * np.log10(diff / (body_peak + 1e-9) + 1e-12)
    t_ms = (np.arange(len(diff)) / sr) * 1000.0
    return t_ms, slew_db


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    onset = float(sys.argv[2]) if len(sys.argv) > 2 else 3.3

    pr159_p = out_dir / "voice-steal-pr159-regression.wav"
    fixed_p = out_dir / "voice-steal-fixed.wav"
    if not pr159_p.is_file():
        pr159_p = out_dir / "voice-steal-before.wav"
    if not fixed_p.is_file():
        fixed_p = out_dir / "voice-steal-after.wav"
    if not pr159_p.is_file() or not fixed_p.is_file():
        print("missing steal wavs (need pr159-regression + fixed)", file=sys.stderr)
        return 1

    pr159, sr = load_mono(pr159_p)
    fixed, sr2 = load_mono(fixed_p)
    assert sr == sr2

    slew_pr159 = max_slew_vs_body_db(pr159, sr, onset)
    slew_fixed = max_slew_vs_body_db(fixed, sr, onset)

    metrics_path = out_dir / "voice-steal-metrics.json"
    metrics: dict = {}
    if metrics_path.is_file():
        metrics = json.loads(metrics_path.read_text())
    metrics.update(
        {
            "steal_onset_sec": onset,
            "max_slew_vs_body_db_pr159_regression": slew_pr159,
            "max_slew_vs_body_db_fixed": slew_fixed,
            "slew_improvement_pr159_to_fixed_db": slew_pr159 - slew_fixed,
            "plot_compare": "pr159_regression_vs_fixed",
        }
    )
    metrics_path.write_text(json.dumps(metrics, indent=2) + "\n")

    i0 = int(onset * sr)
    win_wave = int(0.028 * sr)
    t_wave = (np.arange(win_wave) / sr) * 1000.0

    t_slew, slew_a = slew_series_db(pr159, sr, onset, 10.0)
    _, slew_b = slew_series_db(fixed, sr, onset, 10.0)

    fig, axes = plt.subplots(3, 1, figsize=(12, 8), dpi=130, sharex=False)
    axes[0].plot(t_wave, pr159[i0 : i0 + win_wave], color="#ff6b6b", linewidth=0.85, label="#159 smart steal (regression)")
    axes[0].set_ylabel("Amplitude")
    axes[0].set_title(f"7th-note poly steal @ {onset:.2f} s — waveform")
    axes[0].grid(True, alpha=0.25)
    axes[0].legend(loc="upper right", fontsize=8)

    axes[1].plot(t_wave, fixed[i0 : i0 + win_wave], color="#4ecdc4", linewidth=0.85, label="This PR (oldest-voice steal)")
    axes[1].set_ylabel("Amplitude")
    axes[1].set_title(f"Fixed steal — slew metric {slew_fixed:.2f} dB (vs #159 {slew_pr159:.2f} dB, Δ {slew_pr159 - slew_fixed:+.2f} dB)")
    axes[1].grid(True, alpha=0.25)
    axes[1].legend(loc="upper right", fontsize=8)

    axes[2].plot(t_slew, slew_a, color="#ff6b6b", linewidth=0.9, alpha=0.9, label=f"#159 regression (peak slew {slew_pr159:.2f} dB)")
    axes[2].plot(t_slew, slew_b, color="#4ecdc4", linewidth=0.9, alpha=0.9, label=f"This PR (peak slew {slew_fixed:.2f} dB)")
    axes[2].set_xlabel("Time (ms from steal onset)")
    axes[2].set_ylabel("|Δsample| vs body (dB)")
    axes[2].set_title("Zoomed slew / derivative (10 ms window) — more negative is smoother")
    y_hi = max(float(np.max(slew_a)), float(np.max(slew_b))) + 2.0
    axes[2].set_ylim(-82.0, min(y_hi, -20.0))
    axes[2].grid(True, alpha=0.25)
    axes[2].legend(loc="upper right", fontsize=8)

    fig.tight_layout()
    fig.savefig(out_dir / "voice-steal-onset.png")
    plt.close(fig)

    print(json.dumps({"slew_pr159_db": slew_pr159, "slew_fixed_db": slew_fixed}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())