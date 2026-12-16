#!/usr/bin/env python3
"""Pass 2: snare spectral elite metrics + before/after FFT overlay."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
OUT = REPO / "docs" / "elite-pass" / "TrapForge" / "pass2-snare-spectral"


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
        width = wf.getsampwidth()
    if width == 3:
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


def spectrum_db(samples: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = min(len(samples), int(sr * 0.28))
    x = samples[:n]
    win = np.hanning(len(x))
    spec = np.abs(np.fft.rfft(x * win))
    freqs = np.fft.rfftfreq(len(x), 1.0 / sr)
    db = 20 * np.log10(spec + 1e-12)
    return freqs, db


def band_ratio_db(samples: np.ndarray, sr: int, snap_lo: float, snap_hi: float, body_lo: float, body_hi: float) -> float:
    n = len(samples)
    spec = np.abs(np.fft.rfft(samples * np.hanning(n)))
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    power = spec**2

    def band(lo: float, hi: float) -> float:
        m = (freqs >= lo) & (freqs <= hi)
        return float(power[m].sum()) if m.any() else 0.0

    snap = band(snap_lo, snap_hi)
    body = band(body_lo, body_hi)
    if snap <= 1e-24 or body <= 1e-24:
        return -120.0
    return 20.0 * np.log10(np.sqrt(snap / body))


def onset_jump_norm(samples: np.ndarray, sr: int, win_s: float = 0.002) -> float:
    win = max(1, int(win_s * sr))
    seg = samples[: win + 1]
    peak = float(np.max(np.abs(seg))) if len(seg) else 0.0
    if peak <= 1e-8:
        return 0.0
    jump = float(np.max(np.abs(np.diff(seg)))) if len(seg) > 1 else 0.0
    return jump / peak


def main() -> None:
    before = json.loads((OUT / "before_measure.json").read_text())
    after = json.loads((OUT / "after_measure.json").read_text())

    wav_before = OUT / "demo_snare_before.wav"
    if wav_before.exists() and "snare_snap_2p5k_8k_vs_body_120_350_db" not in before:
        sb, sr = read_mono_wav(wav_before)
        before["snare_snap_2p5k_8k_vs_body_120_350_db"] = band_ratio_db(sb, sr, 2500, 8000, 120, 350)
        before["snare_onset_max_jump_normalized"] = onset_jump_norm(sb, sr)
        (OUT / "before_measure.json").write_text(json.dumps(before, indent=2) + "\n")

    metrics = {
        "plugin": "TRAP-FORGE",
        "pass": "2-snare-spectral",
        "sample_rate_hz": before["sample_rate_hz"],
        "buffer_samples": before["buffer"],
        "primary_fix": "layered_phonk_snare_bandlimited_snap",
        "measured": {
            "before": before,
            "after": after,
            "delta": {
                "snare_alias_above_4k_norm_db": after["snare_alias_above_4k_norm_db"]
                - before["snare_alias_above_4k_norm_db"],
                "snare_snap_2p5k_8k_vs_body_120_350_db": after["snare_snap_2p5k_8k_vs_body_120_350_db"]
                - before["snare_snap_2p5k_8k_vs_body_120_350_db"],
                "snare_onset_max_jump_normalized": after["snare_onset_max_jump_normalized"]
                - before["snare_onset_max_jump_normalized"],
                "estimated_cpu_pct_48k_512_one_voice": after["estimated_cpu_pct_48k_512_one_voice"]
                - before["estimated_cpu_pct_48k_512_one_voice"],
            },
        },
        "notes": [
            "snare_alias_above_4k_norm_db is sqrt(HF energy above 4 kHz / total) in dB (lower = less harsh broadband HF).",
            "snare_snap_2p5k_8k_vs_body_120_350_db is snap-band vs body-band energy ratio (higher = more underground snap vs thunk).",
        ],
    }
    (OUT / "metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    wav_b = OUT / "demo_snare_before.wav"
    wav_a = OUT / "demo_snare_after.wav"
    sb, sr = read_mono_wav(wav_b)
    sa, _ = read_mono_wav(wav_a)
    fb, db_b = spectrum_db(sb, sr)
    fa, db_a = spectrum_db(sa, sr)

    fig, ax = plt.subplots(figsize=(9, 4.5), dpi=120)
    ax.plot(fb, db_b, linewidth=1.0, label="before (raw white noise)", alpha=0.85)
    ax.plot(fa, db_a, linewidth=1.0, label="after (membrane + BP snap + flam)", alpha=0.85)
    ax.axvline(4000, color="#888", linestyle="--", linewidth=0.8, label="4 kHz ref")
    ax.axvspan(2500, 8000, color="#4a90d9", alpha=0.08, label="snap band")
    ax.axvspan(120, 350, color="#d94a4a", alpha=0.08, label="body band")
    ax.set_xlim(40, 12000)
    ymax = max(db_b.max(), db_a.max())
    ax.set_ylim(ymax - 85, ymax + 8)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB, relative)")
    ax.set_title("SOUTHSIDE_SNARE — spectral shaping (pass 2)")
    ax.legend(loc="upper right", fontsize=8)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(OUT / "demo_snare_before_after_spectrum.png")
    plt.close(fig)


if __name__ == "__main__":
    main()