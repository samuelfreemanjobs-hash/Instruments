#!/usr/bin/env python3
"""CHORD ENGINE elite pass #5 — voicing register + spectrum plots."""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as w:
        sr = w.getframerate()
        frames = w.readframes(w.getnframes())
    samples = np.frombuffer(frames, dtype=np.int16).astype(np.float64) / 32768.0
    return samples, sr


def spectrum_png(wav_path: Path, out_path: Path, title: str) -> None:
    mono, sr = read_mono_wav(wav_path)
    if len(mono) < 4096:
        return
    n = 1 << 14
    seg = mono[-n:]
    win = np.hanning(n)
    fft = np.fft.rfft(seg * win)
    mag = 20 * np.log10(np.maximum(np.abs(fft), 1e-12) / n + 1e-12)
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    fig, ax = plt.subplots(figsize=(8, 3.2))
    ax.plot(freqs, mag, color="#4c72b0", linewidth=0.8)
    ax.set_xlim(20, sr / 2)
    ax.set_ylim(-90, 0)
    ax.set_xlabel("Hz")
    ax.set_ylabel("dBFS (rel.)")
    ax.set_title(title)
    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=120)
    plt.close(fig)


def voicing_bars(metrics_path: Path, out_path: Path) -> None:
    data = json.loads(metrics_path.read_text())
    before = data["before_parent_branch"]
    after = data["after_this_pr"]
    keys = [
        ("progression_max_midi_note", "Max MIDI note (bank)"),
        ("progression_max_leap_semitones", "Max step leap (semis)"),
    ]
    x = np.arange(len(keys))
    width = 0.35
    fig, ax = plt.subplots(figsize=(7, 3.6))
    bvals = [before[k[0]] for k in keys]
    avals = [after[k[0]] for k in keys]
    ax.bar(x - width / 2, bvals, width, label="Before (pass #4 parent)", color="#c44e52")
    ax.bar(x + width / 2, avals, width, label="After (pass #5 voicing)", color="#55a868")
    ax.set_xticks(x)
    ax.set_xticklabels([k[1] for k in keys])
    ax.set_title("Pass #5 — trap/phonk progression voicing metrics")
    ax.legend()
    fig.tight_layout()
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_path, dpi=120)
    plt.close(fig)


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    args = p.parse_args()
    d = args.evidence_dir
    voicing_bars(d / "metrics.json", d / "plots/pass5_voicing_register_bars.png")
    spectrum_png(
        d / "wavs/after/demo_trap_chord.wav",
        d / "plots/spectrum_trap_chord_after.png",
        "Trap chord audition — after (pass #5 register)",
    )
    spectrum_png(
        d / "wavs/before/demo_trap_chord.wav",
        d / "plots/spectrum_trap_chord_before.png",
        "Trap chord — parent voicing (pass #4 demo render)",
    )


if __name__ == "__main__":
    main()