#!/usr/bin/env python3
"""Pass 6 filter resonance: trap squelch harshness spectrum (non-harmonic vs fund)."""

from __future__ import annotations

import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
EVIDENCE = ROOT / "docs" / "elite-pass"
ART = Path("/opt/cursor/artifacts")


def load_csv(path: Path):
    xs, ys = [], []
    for line in path.read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        a, b = line.split(",", 1)
        xs.append(float(a))
        ys.append(float(b))
    return xs, ys


def main() -> int:
    before_art = ART / "wave9090-filter-res-harsh-before.csv"
    after_art = ART / "wave9090-filter-res-harsh-after.csv"
    before_repo = EVIDENCE / "wave9090-filter-res-harsh-before.csv"
    after_repo = EVIDENCE / "wave9090-filter-res-harsh-after.csv"
    before = before_art if before_art.is_file() else before_repo
    after = after_art if after_art.is_file() else after_repo
    if not before.is_file() or not after.is_file():
        raise SystemExit(f"Run Wave9090EliteMeasurements first (CSV in {ART})")

    xb, yb = load_csv(before)
    xa, ya = load_csv(after)

    fig, ax = plt.subplots(figsize=(10, 4.5), dpi=120)
    ax.plot(xb, yb, label="Before (pass 5 linear SVF)", color="#c44", linewidth=0.85, alpha=0.9)
    ax.plot(xa, ya, label="After (pass 6 soft-limited feedback)", color="#2a8", linewidth=0.85, alpha=0.9)
    ax.set_xlim(500, 18000)
    ax.set_ylim(-90, 0)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Non-harmonic level vs fundamental (dB)")
    ax.set_title("WAVE-9090 pass 6 — high-Q trap squelch HF residual")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="upper right", fontsize=8)
    fig.tight_layout()

    out_art = ART / "wave9090-filter-resonance-spectrum.png"
    out_repo = EVIDENCE / "wave9090-filter-resonance-spectrum.png"
    fig.savefig(out_art)
    fig.savefig(out_repo)
    print(f"wrote {out_art}")
    print(f"wrote {out_repo}")
    return 0


if __name__ == "__main__":
    sys.exit(main())