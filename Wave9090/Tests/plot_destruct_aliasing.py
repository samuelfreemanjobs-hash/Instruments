#!/usr/bin/env python3
"""Plot destructive 808 FFT before/after (elite pass 4). CSVs are artifacts-only."""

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
    ax.plot(hb, db_b, label="PR #202 destruct (VoiceManager bench)", color="#c44", alpha=0.85, linewidth=1.0)
    ax.plot(ha, db_a, label="Pass 4 destruct (production VoiceManager)", color="#2a8", alpha=0.85, linewidth=1.0)
    ax.set_xlim(40, 18000)
    ax.set_xscale("log")
    ax.set_ylim(-140, -20)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB)")
    ax.set_title("WAVE-9090 phonk 808 — identical VoiceManager chain HF hash")
    ax.grid(True, which="both", alpha=0.25)
    ax.legend(loc="upper right")
    out = EVIDENCE / "wave9090-destruct-aliasing-spectrum.png"
    fig.tight_layout()
    fig.savefig(out, dpi=150)
    print(out)


if __name__ == "__main__":
    main()