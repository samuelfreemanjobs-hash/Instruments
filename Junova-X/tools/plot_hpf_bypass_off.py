#!/usr/bin/env python3
"""Master HPF bypass (mode >0 -> 0): instant vs 72 ms wet mix fade."""
from __future__ import annotations

import json
import math
import struct
import sys
import wave
from pathlib import Path

import numpy as np

try:
    import matplotlib.pyplot as plt
except ImportError:
    import subprocess

    subprocess.check_call([sys.executable, "-m", "pip", "install", "-q", "matplotlib"])
    import matplotlib.pyplot as plt


def load_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
        data = np.array(struct.unpack(f"<{len(raw)//2}h", raw), dtype=np.float64) / 32768.0
        if wf.getnchannels() > 1:
            data = data.reshape(-1, wf.getnchannels())[:, 0]
    return data, sr


def max_slew_vs_body_db(buf: np.ndarray, sr: int, onset_sec: float, win_ms: float = 2.2) -> float:
    i0 = int(onset_sec * sr)
    win = max(16, int(win_ms * 0.001 * sr))
    if i0 + win >= len(buf):
        return -120.0
    body_peak = float(np.max(np.abs(buf[i0 + win // 2 : i0 + win])))
    diff = np.abs(np.diff(buf[i0 : i0 + win]))
    return float(20.0 * math.log10(float(np.max(diff)) / (body_peak + 1e-9) + 1e-12))


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    step_sec = float(sys.argv[2]) if len(sys.argv) > 2 else 0.5
    before_p = out_dir / "hpf-bypass-off-before.wav"
    after_p = out_dir / "hpf-bypass-off-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing hpf-bypass-off wavs", file=sys.stderr)
        return 1

    before, sr = load_mono(before_p)
    after, _ = load_mono(after_p)
    slew_b = max_slew_vs_body_db(before, sr, step_sec)
    slew_a = max_slew_vs_body_db(after, sr, step_sec)

    fig, ax = plt.subplots(figsize=(10, 4.5), dpi=120)
    t0 = int((step_sec - 0.08) * sr)
    t1 = int((step_sec + 0.12) * sr)
    tb = np.arange(t0, t1) / sr
    ax.plot(tb, before[t0:t1], label="before (instant bypass)", alpha=0.85, linewidth=1.2)
    ax.plot(tb, after[t0:t1], label="after (72 ms fade)", alpha=0.85, linewidth=1.2)
    ax.axvline(step_sec, color="0.5", linestyle="--", linewidth=0.9)
    ax.set_title("HPF bypass off @ {:.2f} s — onset (slew {:.2f} → {:.2f} dB)".format(step_sec, slew_b, slew_a))
    ax.set_xlabel("time (s)")
    ax.set_ylabel("amplitude")
    ax.legend(loc="upper right")
    ax.grid(True, alpha=0.25)
    fig.tight_layout()
    fig.savefig(out_dir / "hpf-bypass-off-onset.png")
    plt.close(fig)

    metrics = {
        "hpf_off_step_sec": step_sec,
        "max_slew_vs_body_db_before": slew_b,
        "max_slew_vs_body_db_after": slew_a,
        "slew_improvement_db": slew_b - slew_a,
        "sr": sr,
    }
    (out_dir / "hpf-bypass-off-metrics.json").write_text(json.dumps(metrics, indent=2))
    print("hpf_bypass_off_plot ok improvement_db=", metrics["slew_improvement_db"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())