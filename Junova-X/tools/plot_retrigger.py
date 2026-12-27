#!/usr/bin/env python3
"""Plot fast same-note 16th retriggers: ladder reset regression vs preserved filter state."""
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


def max_slew_vs_body_db(buf: np.ndarray, sr: int, onset_sec: float, win_ms: float = 4.0) -> float:
    i0 = int(onset_sec * sr)
    win = max(16, int(win_ms * 0.001 * sr))
    if i0 + win >= len(buf):
        return -120.0
    body_peak = float(np.max(np.abs(buf[i0 + win // 2 : i0 + win])))
    diff = np.abs(np.diff(buf[i0 : i0 + win]))
    max_diff = float(np.max(diff))
    return 20.0 * math.log10(max_diff / (body_peak + 1e-9) + 1e-12)


def worst_retrig_amp_bump_proxy(buf: np.ndarray, sr: int, onset_sec: float, win_ms: float = 3.5) -> float:
    i0 = int(onset_sec * sr)
    win = max(8, int(win_ms * 0.001 * sr))
    if i0 + win >= len(buf):
        return -120.0
    body_peak = float(np.max(np.abs(buf[i0 + 4 : min(i0 + win, i0 + 64)])))
    spike = float(np.max(np.abs(buf[i0 : i0 + min(win // 2, 48)])))
    return 20.0 * math.log10(spike / (body_peak + 1e-9) + 1e-12)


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
    period_sec = float(sys.argv[2]) if len(sys.argv) > 2 else 0.08

    before_p = out_dir / "retrigger-16th-before.wav"
    after_p = out_dir / "retrigger-16th-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing retrigger wavs", file=sys.stderr)
        return 1

    before, sr = load_mono(before_p)
    after, sr2 = load_mono(after_p)
    assert sr == sr2

    txt_path = out_dir / "retrigger-metrics.txt"
    metrics: dict = {"retrigger_period_sec": period_sec, "peak_ceiling_dbfs": -0.5}
    if txt_path.is_file():
        for line in txt_path.read_text().splitlines():
            if "=" in line:
                k, v = line.split("=", 1)
                try:
                    metrics[k] = float(v)
                except ValueError:
                    metrics[k] = v
    else:
        metrics["worst_slew_vs_body_db_before"] = -120.0
        metrics["worst_slew_vs_body_db_after"] = -120.0

    metrics["harness"] = (
        "C4 zero-sustain pluck, 80 ms same-note retriggers — before: ladder reset + legacy legato skip; "
        "after: preserved filter + full legato re-attack"
    )
    (out_dir / "retrigger-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    worst_before = float(metrics.get("worst_slew_vs_body_db_before", 0))
    worst_after = float(metrics.get("worst_slew_vs_body_db_after", 0))
    plot_onset = period_sec
    worst_plot = -120.0
    for k in range(2, 18):
        t = k * period_sec
        delta = max_slew_vs_body_db(before, sr, t) - max_slew_vs_body_db(after, sr, t)
        if delta > worst_plot:
            worst_plot = delta
            plot_onset = t
    i0 = int(plot_onset * sr)
    win_wave = int(0.022 * sr)
    t_wave = (np.arange(win_wave) / sr) * 1000.0

    t_slew, slew_a = slew_series_db(before, sr, plot_onset, 8.0)
    _, slew_b = slew_series_db(after, sr, plot_onset, 8.0)

    imp = worst_before - worst_after
    amp_b = float(metrics.get("worst_amp_bump_db_before", 0))
    amp_a = float(metrics.get("worst_amp_bump_db_after", 0))

    fig, axes = plt.subplots(3, 1, figsize=(12, 8), dpi=130)
    axes[0].plot(t_wave, before[i0 : i0 + win_wave], color="#ff6b6b", linewidth=0.9, label="Before (ladder reset + legacy legato skip)")
    axes[0].plot(t_wave, after[i0 : i0 + win_wave], color="#4ecdc4", linewidth=0.9, alpha=0.85, label="After (preserve ladder + legato re-attack)")
    axes[0].set_ylabel("Amplitude (linear)")
    axes[0].set_xlabel("Time (ms from note onset)")
    axes[0].set_title(f"Same-note 16th retrigger @ t = {plot_onset:.2f} s — overlaid waveforms")
    axes[0].grid(True, alpha=0.25)
    axes[0].legend(loc="upper right", fontsize=8)

    diff = before[i0 : i0 + win_wave] - after[i0 : i0 + win_wave]
    axes[1].plot(t_wave, diff, color="#9b59b6", linewidth=0.9, label="Before − after")
    axes[1].set_ylabel("Δ amplitude")
    axes[1].set_xlabel("Time (ms from note onset)")
    axes[1].set_title(
        f"Improvement — slew {worst_before:.2f} → {worst_after:.2f} dB (Δ {imp:+.2f} dB smoother); "
        f"amp bump {amp_b:.2f} → {amp_a:.2f} dB"
    )
    axes[1].grid(True, alpha=0.25)
    axes[1].legend(loc="upper right", fontsize=8)

    axes[2].plot(t_slew, slew_a, color="#ff6b6b", linewidth=0.9, label=f"Before peak slew {max_slew_vs_body_db(before, sr, plot_onset):.2f} dB")
    axes[2].plot(t_slew, slew_b, color="#4ecdc4", linewidth=0.9, label=f"After peak slew {max_slew_vs_body_db(after, sr, plot_onset):.2f} dB")
    axes[2].set_xlabel("Time (ms from note onset)")
    axes[2].set_ylabel("|Δsample| / body level (dB)")
    axes[2].set_title("Sample-to-sample slew — lower / more negative is smoother (less click)")
    y_hi = max(float(np.max(slew_a)), float(np.max(slew_b))) + 1.5
    axes[2].set_ylim(min(-35.0, float(np.min(slew_b)) - 3.0), max(y_hi, 8.0))
    axes[2].grid(True, alpha=0.25)
    axes[2].legend(loc="upper right", fontsize=8)

    fig.tight_layout()
    fig.savefig(out_dir / "retrigger-onset.png")
    plt.close(fig)

    choke_before_p = out_dir / "retrigger-choke-before.wav"
    choke_after_p = out_dir / "retrigger-choke-after.wav"
    if choke_before_p.is_file() and choke_after_p.is_file():
        cb, _sr = load_mono(choke_before_p)
        ca, _ = load_mono(choke_after_p)
        plot_onset_c = period_sec
        for k in range(2, 18):
            t = k * period_sec
            if worst_retrig_amp_bump_proxy(cb, sr, t) > worst_retrig_amp_bump_proxy(ca, sr, t):
                plot_onset_c = t
                break
        i0c = int(plot_onset_c * sr)
        win_wave = int(0.022 * sr)
        t_wave = (np.arange(win_wave) / sr) * 1000.0
        choke_b = float(metrics.get("choke_amp_bump_db_before", 0))
        choke_a = float(metrics.get("choke_amp_bump_db_after", 0))
        fig2, ax = plt.subplots(1, 1, figsize=(12, 4), dpi=130)
        ax.plot(t_wave, cb[i0c : i0c + win_wave], color="#e74c3c", linewidth=0.9, label="Before (full-rate legato punch)")
        ax.plot(t_wave, ca[i0c : i0c + win_wave], color="#2ecc71", linewidth=0.9, alpha=0.9, label="After (headroom-scaled legato)")
        ax.set_xlabel("Time (ms from retrigger)")
        ax.set_ylabel("Amplitude (linear)")
        ax.set_title(
            f"Trap choke — amp bump {choke_b:.2f} → {choke_a:.2f} dB "
            f"(Δ {choke_b - choke_a:+.2f} dB less punch @ {plot_onset_c:.2f} s)"
        )
        ax.grid(True, alpha=0.25)
        ax.legend(loc="upper right", fontsize=8)
        fig2.tight_layout()
        fig2.savefig(out_dir / "retrigger-choke-onset.png")
        plt.close(fig2)

    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())