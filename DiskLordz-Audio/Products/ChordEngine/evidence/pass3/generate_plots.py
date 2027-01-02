#!/usr/bin/env python3
"""CHORD ENGINE elite pass #3 — spectrum + HF ratio plots."""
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
    plt.plot(freqs, mag, linewidth=0.8)
    plt.xlim(0, 12000)
    plt.ylim(np.max(mag) - 90, np.max(mag) + 3)
    plt.xlabel("Hz")
    plt.ylabel("dB (normalized FFT)")
    plt.title(title)
    plt.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(out, dpi=120)
    plt.close()


def hf_bar(before: dict, after: dict, out: Path) -> None:
    keys = [
        ("hf_energy_ratio_db_trap_chord", "Trap chord (HF/total)"),
        ("hf_energy_ratio_db_midi84", "MIDI 84 tone (HF/total)"),
        ("alias_peak_dbfs_midi72", "Alias spur MIDI 72"),
    ]
    x = np.arange(len(keys))
    width = 0.35
    bvals = [before[k[0]] for k in keys]
    avals = [after[k[0]] for k in keys]
    fig, ax = plt.subplots(figsize=(8.5, 4.5))
    ax.bar(x - width / 2, bvals, width, label="Before (PR #204 branch)", color="#c44e52")
    ax.bar(x + width / 2, avals, width, label="After (sub-osc + darker mix)", color="#2d6cdf")
    ax.set_ylabel("dB (lower = darker or cleaner for HF/alias)")
    ax.set_title("Pass #3 measurable gains (offline harness)")
    ax.set_xticks(x, [k[1] for k in keys], rotation=12, ha="right")
    ax.legend()
    ax.grid(True, axis="y", alpha=0.25)
    fig.tight_layout()
    out.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out, dpi=120)
    plt.close(fig)


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    args = p.parse_args()
    d = args.evidence_dir
    before = parse_metrics(d / "metrics_before_stdout.txt")
    after = parse_metrics(d / "metrics_after_stdout.txt")
    hf_bar(before, after, d / "plots" / "pass3_hf_alias_bars.png")
    spectrum_png(
        d / "wavs" / "before" / "demo_trap_chord.wav",
        d / "plots" / "spectrum_trap_chord_before.png",
        "Trap chord audition — before",
    )
    spectrum_png(
        d / "wavs" / "after" / "demo_trap_chord.wav",
        d / "plots" / "spectrum_trap_chord_after.png",
        "Trap chord audition — after (sub-osc post-attack)",
    )
    spectrum_png(
        d / "wavs" / "before" / "demo_single_c6.wav",
        d / "plots" / "spectrum_midi84_before.png",
        "MIDI 84 tone — before",
    )
    spectrum_png(
        d / "wavs" / "after" / "demo_single_c6.wav",
        d / "plots" / "spectrum_midi84_after.png",
        "MIDI 84 tone — after",
    )


if __name__ == "__main__":
    main()