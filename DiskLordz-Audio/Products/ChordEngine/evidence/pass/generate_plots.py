#!/usr/bin/env python3
"""CHORD ENGINE elite pass #2 — honest raw peak plots from metrics.json."""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def load_mono_wav(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as wf:
        n = wf.getnframes()
        raw = wf.readframes(n)
        return np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0


def peak_levels_bar(metrics: dict, out: Path) -> None:
    before = metrics["before_parent_branch"]
    after = metrics["after_this_pr"]
    keys = [
        ("output_peak_dbfs_1voice", "1 note"),
        ("output_peak_dbfs_chord", "4 notes"),
        ("output_peak_dbfs_8voice", "8 notes"),
    ]
    x = np.arange(len(keys))
    width = 0.35
    before_vals = [before[k[0]] for k in keys]
    after_vals = [after[k[0]] for k in keys]

    fig, ax = plt.subplots(figsize=(8, 4.5))
    b1 = ax.bar(x - width / 2, before_vals, width, label="Before (pass #1 branch)", color="#c44e52")
    b2 = ax.bar(x + width / 2, after_vals, width, label="After (smooth env + ceiling)", color="#2d6cdf")
    ax.set_ylabel("Peak (dBFS) — raw 0.8 s render, no WAV normalize")
    ax.set_title("Preview audition level vs voice count (same velocity & window)")
    ax.set_xticks(x, [k[1] for k in keys])
    ymin = min(before_vals + after_vals) - 4
    ymax = max(before_vals + after_vals) + 4
    ax.set_ylim(ymin, ymax)
    ax.axhline(-0.5, color="#333", linestyle="--", linewidth=0.8, label="−0.5 dBFS ceiling")
    ax.legend(loc="lower left")
    ax.grid(True, axis="y", alpha=0.25)
    for bars in (b1, b2):
        for bar in bars:
            h = bar.get_height()
            ax.text(bar.get_x() + bar.get_width() / 2, h + 0.35, f"{h:.1f}", ha="center", fontsize=8)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=120)
    plt.close(fig)


def waveform_peak_region(wav: Path, out: Path, title: str) -> None:
    x = load_mono_wav(wav)
    peak = float(np.max(np.abs(x)))
    peak_db = 20.0 * np.log10(peak) if peak > 0 else -120.0
    n = min(len(x), int(0.08 * 48000))
    t = np.arange(n) / 48000.0
    plt.figure(figsize=(9, 3.5))
    plt.plot(t * 1000.0, x[:n], linewidth=0.7, color="#2d6cdf")
    plt.ylabel("Amplitude")
    plt.xlabel("Time (ms)")
    plt.title(f"{title}\nfile peak {peak_db:.2f} dBFS (un-normalized)")
    plt.grid(True, alpha=0.25)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    args = p.parse_args()
    d = args.evidence_dir
    metrics = json.loads((d / "metrics.json").read_text())
    peak_levels_bar(metrics, d / "plots" / "peak_1_4_8_voice_raw_dbfs.png")
    waveform_peak_region(
        d / "wavs" / "before" / "raw_8voice.wav",
        d / "plots" / "waveform_8voice_before_raw.png",
        "8-voice raw render — before",
    )
    waveform_peak_region(
        d / "wavs" / "after" / "raw_8voice.wav",
        d / "plots" / "waveform_8voice_after_raw.png",
        "8-voice raw render — after",
    )


if __name__ == "__main__":
    main()