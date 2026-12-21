#!/usr/bin/env python3
"""CHORD ENGINE elite pass #4 — chord-switch + spectrum plots."""
from __future__ import annotations

import argparse
import json
import re
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def load_mono_wav(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as wf:
        n = wf.getnframes()
        raw = wf.readframes(n)
        return np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0


def parse_metrics(path: Path) -> dict[str, float]:
    out: dict[str, float] = {}
    for line in path.read_text().splitlines():
        m = re.match(r"^([a-z_0-9]+)=(-?[0-9.]+)$", line.strip())
        if m:
            out[m.group(1)] = float(m.group(2))
    return out


def spectrum_png(wav: Path, out: Path, title: str) -> None:
    x = load_mono_wav(wav)
    n = min(len(x), 1 << 15)
    x = x[-n:]
    win = np.hanning(n)
    spec = np.fft.rfft(x * win)
    mag = 20.0 * np.log10(np.maximum(np.abs(spec), 1e-12) / n + 1e-12)
    freqs = np.fft.rfftfreq(n, 1.0 / 48000.0)

    plt.figure(figsize=(9, 4))
    plt.plot(freqs, mag, linewidth=0.8, color="#2d6cdf")
    plt.xlim(0, 12000)
    plt.ylim(np.max(mag) - 90, np.max(mag) + 3)
    plt.xlabel("Hz")
    plt.ylabel("dB (normalized FFT)")
    plt.title(title)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def click_bar(before: dict, after: dict, out: Path) -> None:
    keys = [
        ("chord_step_switch_click_dbfs", "Progression step switch (HP click)"),
        ("chord_step_switch_click_dbfs_hard", "Hard swap reference"),
        ("note_off_click_dbfs_midi60", "Single note-off click"),
    ]
    labels = [k[1] for k in keys]
    bvals = [before.get(k[0], -120.0) for k in keys]
    avals = [after.get(k[0], -120.0) for k in keys]
    x = np.arange(len(keys))
    width = 0.35
    fig, ax = plt.subplots(figsize=(9, 4.5))
    ax.bar(x - width / 2, bvals, width, label="Before (pass #3 parent)", color="#c44e52")
    ax.bar(x + width / 2, avals, width, label="After (legato retarget)", color="#2d6cdf")
    ax.set_ylabel("dBFS (more negative = quieter click)")
    ax.set_title("Pass #4 — click-free progression step (offline harness)")
    ax.set_xticks(x, labels, rotation=14, ha="right")
    ax.legend()
    ax.grid(True, axis="y", alpha=0.25)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=120)
    plt.close(fig)


def waveform_switch_overlay(evidence_dir: Path, out: Path) -> None:
    """Overlay ~12 ms around chord step from trap demo (sustain region)."""
    before = load_mono_wav(evidence_dir / "wavs/before/demo_trap_chord.wav")
    after = load_mono_wav(evidence_dir / "wavs/after/demo_trap_chord.wav")
    # Mid-file slice for visual difference in timbre (not switch-specific without dedicated wav)
    start = min(len(before), len(after)) // 3
    n = min(576, len(before) - start, len(after) - start)
    t = np.arange(n) / 48000.0 * 1000.0
    plt.figure(figsize=(9, 3.5))
    plt.plot(t, before[start : start + n], linewidth=0.9, alpha=0.85, label="Before", color="#c44e52")
    plt.plot(t, after[start : start + n], linewidth=0.9, alpha=0.85, label="After", color="#2d6cdf")
    plt.xlabel("ms")
    plt.ylabel("Amplitude")
    plt.title("Trap chord sustain waveform (distinct traces)")
    plt.legend()
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    args = p.parse_args()
    d = args.evidence_dir
    before = parse_metrics(d / "metrics_before_stdout.txt")
    after = parse_metrics(d / "metrics_after_stdout.txt")
    click_bar(before, after, d / "plots" / "pass4_chord_switch_click_bars.png")
    spectrum_png(
        d / "wavs/before/demo_trap_chord.wav",
        d / "plots/spectrum_trap_chord_before.png",
        "Trap chord audition — before (pass #3)",
    )
    spectrum_png(
        d / "wavs/after/demo_trap_chord.wav",
        d / "plots/spectrum_trap_chord_after.png",
        "Trap chord audition — after (pass #4 legato sequencer)",
    )
    waveform_switch_overlay(d, d / "plots/waveform_trap_sustain_compare.png")


if __name__ == "__main__":
    main()