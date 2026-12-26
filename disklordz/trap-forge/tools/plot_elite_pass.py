#!/usr/bin/env python3
"""Merge TrapForge elite measure JSON + write spectrum PNGs."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
OUT = REPO / "docs" / "elite-pass" / "TrapForge"


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
    if wf.getsampwidth() == 3:
        vals = []
        for i in range(0, len(raw), 3):
            b = raw[i : i + 3]
            v = struct.unpack("<i", b + b"\x00")[0]
            if v >= 1 << 23:
                v -= 1 << 24
            vals.append(v / float(1 << 23))
        return np.array(vals, dtype=np.float64), sr
    samples = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    return samples, sr


def spectrum_png(samples: np.ndarray, sr: int, out: Path, title: str) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    n = min(len(samples), int(sr * 0.35))
    x = samples[:n]
    win = np.hanning(len(x))
    spec = np.abs(np.fft.rfft(x * win))
    freqs = np.fft.rfftfreq(len(x), 1.0 / sr)
    db = 20 * np.log10(spec + 1e-12)

    fig, ax = plt.subplots(figsize=(8, 4), dpi=120)
    ax.plot(freqs, db, linewidth=0.8)
    ax.set_xlim(20, sr / 2)
    ax.set_ylim(db.max() - 90, db.max() + 6)
    ax.set_xlabel("Hz")
    ax.set_ylabel("dB (relative)")
    ax.set_title(title)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)


def main() -> None:
    before = json.loads((OUT / "before_measure.json").read_text())
    after = json.loads((OUT / "after_measure.json").read_text())

    def glide_norm(data: dict) -> float:
        if "glide_end_window_max_jump_normalized" in data:
            return float(data["glide_end_window_max_jump_normalized"])
        # Backfill from WAV if missing
        wav = OUT / "demo_808_glide_before.wav"
        if data.get("tag") == "before" and wav.exists():
            samples, sr = read_mono_wav(wav)
            center = int(0.12 * sr)
            win = int(0.002 * sr)
            seg = samples[max(0, center - win) : center + win]
            peak = float(np.max(np.abs(seg))) if len(seg) else 1.0
            jump = float(np.max(np.abs(np.diff(seg)))) if len(seg) > 1 else 0.0
            return jump / max(peak, 1e-12)
        return 0.0

    before_norm = glide_norm(before)
    after_norm = float(after.get("glide_end_window_max_jump_normalized", 0.0))

    metrics = {
        "plugin": "TRAP-FORGE",
        "sample_rate_hz": before["sample_rate_hz"],
        "buffer_samples": before["buffer"],
        "primary_fix": "808_smooth_glide_plus_oversampled_tx_drive",
        "measured": {
            "before": before,
            "after": after,
            "delta": {
                "kick_peak_dbfs": after["kick_peak_dbfs"] - before["kick_peak_dbfs"],
                "kick_alias_above_8k_vs_fund_db": after["kick_alias_above_8k_vs_fund_db"]
                - before["kick_alias_above_8k_vs_fund_db"],
                "glide_end_window_max_jump_normalized": after_norm - before_norm,
                "estimated_cpu_pct_48k_512_one_voice": after["estimated_cpu_pct_48k_512_one_voice"]
                - before["estimated_cpu_pct_48k_512_one_voice"],
            },
        },
        "notes": [
            "legacy_glide_dfdt_jump_hz_per_s is the analytic df/dt discontinuity of the old power-law glide (measured).",
            "glide_end_window_max_jump is the max |Δsample| in a ±2 ms window at glide end (measured).",
            "tx_drive_applied_in_render was false before; after applies 4x oversampled tanh using preset tx.drive.",
        ],
    }

    (OUT / "metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    for stem in ("demo_808_glide", "demo_kick"):
        for tag in ("before", "after"):
            wav = OUT / f"{stem}_{tag}.wav"
            if wav.exists():
                samples, sr = read_mono_wav(wav)
                spectrum_png(
                    samples,
                    sr,
                    OUT / f"{stem}_{tag}_spectrum.png",
                    f"{stem} ({tag})",
                )


if __name__ == "__main__":
    main()