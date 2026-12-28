#!/usr/bin/env python3
"""Pass 6 filter resonance: trap squelch harshness spectrum (non-harmonic vs fund)."""

from __future__ import annotations

import json
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
EVIDENCE = ROOT / "docs" / "elite-pass"
ART = Path("/opt/cursor/artifacts")


def load_bundle(path: Path):
    data = json.loads(path.read_text())
    xb = [p["hz"] for p in data["plot_before_pass5"]]
    yb = [p["db_vs_fund"] for p in data["plot_before_pass5"]]
    xa = [p["hz"] for p in data["plot_after_pass6"]]
    ya = [p["db_vs_fund"] for p in data["plot_after_pass6"]]
    return xb, yb, xa, ya


def load_pair(before: Path, after: Path):
    def side(p: Path):
        pts = json.loads(p.read_text())["points"]
        return [p_["hz"] for p_ in pts], [p_["db_vs_fund"] for p_ in pts]

    xb, yb = side(before)
    xa, ya = side(after)
    return xb, yb, xa, ya


def main() -> int:
    bundle_repo = EVIDENCE / "wave9090-filter-res-harsh-spectrum.json"
    bundle_art = ART / "wave9090-filter-res-harsh-spectrum.json"
    if bundle_art.is_file():
        xb, yb, xa, ya = load_bundle(bundle_art)
    elif bundle_repo.is_file():
        xb, yb, xa, ya = load_bundle(bundle_repo)
    else:
        before = ART / "wave9090-filter-res-harsh-before.json"
        after = ART / "wave9090-filter-res-harsh-after.json"
        if not before.is_file():
            before = EVIDENCE / "wave9090-filter-res-harsh-before.json"
            after = EVIDENCE / "wave9090-filter-res-harsh-after.json"
        if not before.is_file() or not after.is_file():
            raise SystemExit(
                f"Run Wave9090EliteMeasurements first (spectrum JSON in {ART} or {EVIDENCE})"
            )
        xb, yb, xa, ya = load_pair(before, after)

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