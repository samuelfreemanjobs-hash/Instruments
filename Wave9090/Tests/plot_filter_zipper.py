#!/usr/bin/env python3
"""Plot filter-envelope pluck opening — sample delta before vs after zipper pass."""
from __future__ import annotations

import struct
import sys
import wave
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

REPO_EVIDENCE = Path(__file__).resolve().parents[1] / "docs" / "elite-pass"
ARTIFACTS = Path("/opt/cursor/artifacts")


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
    samples = np.array(struct.unpack(f"<{n}h", raw), dtype=np.float64) / 32768.0
    return samples, sr


def max_jump_db_vs_late_rms(x: np.ndarray, attack_samples: int = 3000) -> float:
    attack_end = min(attack_samples, x.size)
    max_jump = float(np.max(np.abs(np.diff(x[:attack_end])))) if attack_end > 1 else 0.0
    sustain_start = min(20000, x.size)
    sustain = x[sustain_start:]
    sustain_rms = float(np.sqrt(np.mean(sustain * sustain))) if sustain.size else 1e-6
    return 20.0 * np.log10(max_jump / max(sustain_rms, 1e-6) + 1e-12)


def main() -> int:
    before = REPO_EVIDENCE / "audio" / "filt-env-pluck-before.wav"
    after = REPO_EVIDENCE / "audio" / "filt-env-pluck-after.wav"
    if not before.exists() or not after.exists():
        print("missing filter pluck WAVs", file=sys.stderr)
        return 1

    bx, sr = read_mono_wav(before)
    ax, sr2 = read_mono_wav(after)
    assert sr == sr2

    t_ms = np.arange(bx.size) / float(sr) * 1000.0
    focus = int(0.035 * sr)
    focus = min(focus, bx.size, ax.size)

    db_before = max_jump_db_vs_late_rms(bx)
    db_after = max_jump_db_vs_late_rms(ax)

    fig, axes = plt.subplots(2, 1, figsize=(11, 6), sharex=True)
    axes[0].plot(t_ms[:focus], bx[:focus], label=f"Before (max Δ vs sustain RMS {db_before:.2f} dB)", linewidth=0.9)
    axes[0].plot(t_ms[:focus], ax[:focus], label=f"After ({db_after:.2f} dB)", linewidth=0.9, alpha=0.9)
    axes[0].set_ylabel("Amplitude")
    axes[0].set_title("WAVE-9090 filter-envelope pluck (A1) — first 35 ms")
    axes[0].legend(loc="upper right")
    axes[0].grid(True, alpha=0.25)

    d_before = np.abs(np.diff(bx[:focus]))
    d_after = np.abs(np.diff(ax[:focus]))
    t_d = t_ms[1:focus]
    axes[1].plot(t_d, 20.0 * np.log10(d_before + 1e-12), label="|Δsample| before (dBFS)", linewidth=0.8)
    axes[1].plot(t_d, 20.0 * np.log10(d_after + 1e-12), label="|Δsample| after", linewidth=0.8)
    axes[1].set_xlabel("Time (ms)")
    axes[1].set_ylabel("|Δsample| (dB)")
    axes[1].set_ylim(-90, 0)
    axes[1].legend(loc="upper right")
    axes[1].grid(True, alpha=0.25)

    out = ARTIFACTS / "wave9090-filter-zipper-waveform.png"
    repo_out = REPO_EVIDENCE / "wave9090-filter-zipper-waveform.png"
    plt.tight_layout()
    plt.savefig(out, dpi=150)
    plt.savefig(repo_out, dpi=150)
    print(f"Wrote {out}")
    print(f"max_jump_vs_sustain_rms_dB before={db_before:.4f} after={db_after:.4f} delta={db_after - db_before:.4f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())