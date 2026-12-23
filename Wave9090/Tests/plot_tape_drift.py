#!/usr/bin/env python3
"""Pass 5 tape drift plots: pitch cents trace + lo-fi render waveform."""

from __future__ import annotations

import csv
import os
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
ART = Path(os.environ.get("WAVE9090_ARTIFACTS", "/opt/cursor/artifacts"))
EVIDENCE = ROOT / "docs" / "elite-pass"


def load_pitch_csv(path: Path) -> tuple[list[float], list[float]]:
    t_ms: list[float] = []
    cents: list[float] = []
    with path.open() as f:
        for row in csv.reader(f):
            if len(row) < 2:
                continue
            t_ms.append(float(row[0]))
            cents.append(float(row[1]))
    return t_ms, cents


def load_wave_csv(path: Path) -> tuple[list[float], list[float]]:
    hz: list[float] = []
    db: list[float] = []
    with path.open() as f:
        for row in csv.reader(f):
            if len(row) < 2:
                continue
            hz.append(float(row[0]))
            db.append(float(row[1]))
    return hz, db


def main() -> None:
    pitch_b = ART / "wave9090-tape-drift-pitch-before.csv"
    pitch_a = ART / "wave9090-tape-drift-pitch-after.csv"
    if not pitch_b.exists() or not pitch_a.exists():
        raise SystemExit(f"Run Wave9090EliteMeasurements first (CSV in {ART})")

    tb, cb = load_pitch_csv(pitch_b)
    ta, ca = load_pitch_csv(pitch_a)

    fig, (ax_pitch, ax_spec) = plt.subplots(2, 1, figsize=(11, 7), sharex=False)

    ax_pitch.plot(tb, cb, label="Before (legacy dual-LFO)", color="#c44", linewidth=0.9, alpha=0.9)
    ax_pitch.plot(ta, ca, label="After (pass 5 wander + breathe)", color="#2a8", linewidth=0.9, alpha=0.9)
    ax_pitch.set_xlabel("Time (ms)")
    ax_pitch.set_ylabel("Instantaneous pitch (cents)")
    ax_pitch.set_title("WAVE-9090 tape macro — pitch drift depth (macro=0.75)")
    ax_pitch.grid(True, alpha=0.25)
    ax_pitch.legend(loc="upper right", fontsize=9)

    wave_b = ART / "wave9090-tape-drift-wave-before.csv"
    wave_a = ART / "wave9090-tape-drift-wave-after.csv"
    if wave_b.exists() and wave_a.exists():
        hb, db_b = load_wave_csv(wave_b)
        ha, db_a = load_wave_csv(wave_a)
        ax_spec.plot(hb, db_b, label="Lo-fi render before", color="#c44", linewidth=0.8, alpha=0.85)
        ax_spec.plot(ha, db_a, label="Lo-fi render after", color="#2a8", linewidth=0.8, alpha=0.85)
        ax_spec.set_xlim(40, 12000)
        ax_spec.set_xscale("log")
        ax_spec.set_xlabel("Frequency (Hz)")
        ax_spec.set_ylabel("Spectrum (dB)")
        ax_spec.set_title("Lo-fi VoiceManager sustain spectrum (peak-normalized −0.5 dBFS)")
        ax_spec.grid(True, which="both", alpha=0.25)
        ax_spec.legend(loc="upper right", fontsize=9)

    out = EVIDENCE / "wave9090-tape-drift-pitch-waveform.png"
    fig.tight_layout()
    fig.savefig(out, dpi=150)
    print(out)


if __name__ == "__main__":
    main()