#!/usr/bin/env python3
"""Filter-envelope pluck — raw amplitude and 0–30 ms |Δsample| (no peak normalization)."""
from __future__ import annotations

import csv
import re
import struct
import sys
import wave
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

REPO_EVIDENCE = Path(__file__).resolve().parents[1] / "docs" / "elite-pass"
ARTIFACTS = Path("/opt/cursor/artifacts")


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
    samples = np.array(struct.unpack(f"<{n}h", raw), dtype=np.float64) / 32768.0
    return samples, sr


def parse_onset_ms(report: Path, key: str) -> float | None:
    if not report.exists():
        return None
    for line in report.read_text().splitlines():
        m = re.match(rf"^{re.escape(key)}=(.+)$", line.strip())
        if m:
            return float(m.group(1))
    return None


def main() -> int:
    report = REPO_EVIDENCE / "wave9090-filter-quality-report.txt"
    before_raw = ARTIFACTS / "filt-env-pluck-before-raw.wav"
    after_raw = ARTIFACTS / "filt-env-pluck-after-raw.wav"
    if before_raw.exists() and after_raw.exists():
        bx, sr = read_mono_wav(before_raw)
        ax, sr2 = read_mono_wav(after_raw)
    else:
        before = REPO_EVIDENCE / "audio" / "filt-env-pluck-before.wav"
        after = REPO_EVIDENCE / "audio" / "filt-env-pluck-after.wav"
        if not before.exists() or not after.exists():
            print("missing filter pluck WAVs", file=sys.stderr)
            return 1
        bx, sr = read_mono_wav(before)
        ax, sr2 = read_mono_wav(after)
        print("warning: using peak-normalized demo WAVs; prefer raw artifacts", file=sys.stderr)
    assert sr == sr2

    focus = int(0.030 * sr)
    focus = min(focus, bx.size, ax.size)
    t_ms = np.arange(focus) / float(sr) * 1000.0

    onset_pr192 = parse_onset_ms(report, "pr192_onset_ms")
    onset_after = parse_onset_ms(report, "after_onset_ms")

    fig, axes = plt.subplots(2, 1, figsize=(11, 6), sharex=True)
    axes[0].plot(t_ms, bx[:focus], label="PR #192 baseline (raw)", linewidth=0.9)
    axes[0].plot(t_ms, ax[:focus], label="Current pass (raw)", linewidth=0.9, alpha=0.9)
    if onset_pr192 is not None:
        axes[0].axvline(onset_pr192, color="#0af", linestyle="--", alpha=0.6, label=f"PR192 onset {onset_pr192:.2f} ms")
    if onset_after is not None:
        axes[0].axvline(onset_after, color="#f80", linestyle="--", alpha=0.6, label=f"After onset {onset_after:.2f} ms")
    axes[0].set_ylabel("Amplitude (linear, unnormalized)")
    axes[0].set_title("WAVE-9090 filter-envelope pluck — first 30 ms (same capture method)")
    axes[0].legend(loc="upper right", fontsize=8)
    axes[0].grid(True, alpha=0.25)

    d_before = np.abs(np.diff(bx[:focus]))
    d_after = np.abs(np.diff(ax[:focus]))
    t_d = t_ms[1:]
    axes[1].plot(t_d, 20.0 * np.log10(d_before + 1e-12), label="|Δsample| PR #192", linewidth=0.8)
    axes[1].plot(t_d, 20.0 * np.log10(d_after + 1e-12), label="|Δsample| current", linewidth=0.8)
    axes[1].set_xlabel("Time (ms)")
    axes[1].set_ylabel("|Δsample| (dBFS-scale)")
    axes[1].set_ylim(-90, 0)
    axes[1].legend(loc="upper right")
    axes[1].grid(True, alpha=0.25)

    out = ARTIFACTS / "wave9090-filter-zipper-waveform.png"
    repo_out = REPO_EVIDENCE / "wave9090-filter-zipper-waveform.png"
    plt.tight_layout()
    plt.savefig(out, dpi=150)
    plt.savefig(repo_out, dpi=150)
    print(f"Wrote {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())