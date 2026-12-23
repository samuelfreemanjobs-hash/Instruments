#!/usr/bin/env python3
from __future__ import annotations

import json
import sys
from pathlib import Path

from plot_elite_spectrum import analyse_wav, plot_overlay

try:
    import matplotlib.pyplot as plt
except ImportError:
    import subprocess

    subprocess.check_call([sys.executable, "-m", "pip", "install", "-q", "matplotlib"])


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    expected = float(sys.argv[2]) if len(sys.argv) > 2 else 2093.0
    before_p = out_dir / "pwm-c7-before.wav"
    after_p = out_dir / "pwm-c7-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        return 1
    before = analyse_wav(before_p, 44100.0, expected)
    after = analyse_wav(after_p, 44100.0, expected)
    plot_overlay(before, after, out_dir / "pwm-c7-spectrum-overlay.png")
    metrics = {
        "before": {k: v for k, v in before.items() if k not in ("freqs", "mag_db")},
        "after": {k: v for k, v in after.items() if k not in ("freqs", "mag_db")},
        "margin_improvement_db": after["worst_below_fund_db"] - before["worst_below_fund_db"],
    }
    (out_dir / "pwm-spectrum-metrics.json").write_text(json.dumps(metrics, indent=2))
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())