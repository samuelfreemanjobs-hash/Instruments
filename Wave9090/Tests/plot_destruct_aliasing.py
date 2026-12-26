#!/usr/bin/env python3
"""Plot destructive 808 alias residual (non-harmonic bins vs fundamental). CSVs from EliteMeasurements."""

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


def load_csv(path: Path) -> tuple[list[float], list[float]]:
    hz: list[float] = []
    db: list[float] = []
    with path.open() as f:
        reader = csv.reader(f)
        for row in reader:
            if len(row) < 2:
                continue
            hz.append(float(row[0]))
            db.append(float(row[1]))
    return hz, db


def main() -> None:
    before = ART / "wave9090-destruct-aliasing-before.csv"
    after = ART / "wave9090-destruct-aliasing-after.csv"
    if not before.exists() or not after.exists():
        raise SystemExit(f"Run Wave9090EliteMeasurements first (CSV in {ART})")

    hb, db_b = load_csv(before)
    ha, db_a = load_csv(after)

    fig, ax = plt.subplots(figsize=(10, 5))
    ax.plot(
        hb,
        db_b,
        label="PR #202 destruct (VoiceManager bench)",
        color="#c44",
        alpha=0.85,
        linewidth=1.0,
        linestyle="none",
        marker=",",
    )
    ax.plot(
        ha,
        db_a,
        label="Pass 4 destruct (production VoiceManager)",
        color="#2a8",
        alpha=0.85,
        linewidth=1.0,
        linestyle="none",
        marker=",",
    )
    ax.axvspan(2500, 6000, color="#88f", alpha=0.08, label="Gate band 2.5–6 kHz")
    ax.axvspan(6000, 18000, color="#f88", alpha=0.08, label="Gate band 6–18 kHz")
    ax.set_xlim(40, 18000)
    ax.set_xscale("log")
    ax.set_ylim(-120, -35)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Non-harmonic level vs fundamental (dB)")
    ax.set_title("WAVE-9090 phonk 808 — destructive HF alias (harmonics masked)")
    ax.grid(True, which="both", alpha=0.25)
    ax.legend(loc="upper right", fontsize=8)
    out = EVIDENCE / "wave9090-destruct-aliasing-spectrum.png"
    fig.tight_layout()
    fig.savefig(out, dpi=150)
    print(out)


if __name__ == "__main__":
    main()