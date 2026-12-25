#!/usr/bin/env python3
"""Pass 4: 808 glide HF alias metrics + glide-window spectrum & waveform."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
OUT = REPO / "docs" / "elite-pass" / "TrapForge" / "pass4-808-glide-anti-alias"

GLIDE_WINDOW_START_S = 0.0
GLIDE_WINDOW_END_S = 0.35
EVIDENCE_PEAK_DBFS = -0.5
GATE_METRIC = "glide_alias_above_6k_vs_fund_db"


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


def time_window(samples: np.ndarray, sr: int, t0: float, t1: float) -> np.ndarray:
    i0 = int(t0 * sr)
    i1 = int(t1 * sr)
    return samples[i0:i1].copy()


def scale_to_peak_dbfs(samples: np.ndarray, peak_dbfs: float) -> np.ndarray:
    peak = float(np.max(np.abs(samples)))
    target = 10.0 ** (peak_dbfs / 20.0)
    if peak <= 1e-12:
        return samples
    return samples * (target / peak)


def rfft_amplitude_dbfs(seg: np.ndarray) -> np.ndarray:
    win = np.hanning(len(seg))
    spec = np.fft.rfft(seg * win)
    norm = float(np.sum(win)) / 2.0
    mag = np.abs(spec) / max(norm, 1e-12)
    return 20.0 * np.log10(np.maximum(mag, 1e-12))


def write_mono_wav_24(path: Path, samples: np.ndarray, sr: int, peak_dbfs: float) -> None:
    scaled = scale_to_peak_dbfs(samples.astype(np.float64), peak_dbfs)
    pcm = np.clip(np.round(scaled * (2**23 - 1)), -(2**23), 2**23 - 1).astype(np.int32)
    raw = bytearray()
    for v in pcm:
        raw.extend(int(v).to_bytes(3, byteorder="little", signed=True))
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(3)
        wf.setframerate(sr)
        wf.writeframes(bytes(raw))


def main() -> None:
    before = json.loads((OUT / "before_measure.json").read_text())
    after = json.loads((OUT / "after_measure.json").read_text())

    numeric_delta_keys = [
        GATE_METRIC,
        "glide_max_sample_jump",
        "glide_end_window_max_jump_normalized",
        "kick_alias_above_8k_vs_fund_db",
        "estimated_cpu_pct_48k_512_one_voice",
        "glide808_only_cpu_pct_48k_512",
    ]
    delta = {
        k: float(after[k]) - float(before[k])
        for k in numeric_delta_keys
        if k in before and k in after
    }

    metrics = {
        "plugin": "TRAP-FORGE",
        "pass": "4-808-glide-anti-alias",
        "sample_rate_hz": before["sample_rate_hz"],
        "buffer_samples": before["buffer"],
        "glide_window_s": [GLIDE_WINDOW_START_S, GLIDE_WINDOW_END_S],
        "evidence_peak_dbfs_target": EVIDENCE_PEAK_DBFS,
        "primary_fix": "808_4x_os_glide_osc_4x_interpolated_tx_drive",
        "gate_metric": GATE_METRIC,
        "measured": {"before": before, "after": after, "delta": delta},
        "notes": [
            "Before 808 = pass-3 stack legacy renderer (base-rate glide + per-sample tanh OS).",
            "After 808 = 4× internal glide osc + 4× interpolated tanh drive.",
            f"Gate: {GATE_METRIC} more negative = less >6 kHz energy vs 60–180 Hz fund (full render).",
        ],
    }
    (OUT / "metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    wav_b = OUT / "demo_808_glide_before.wav"
    wav_a = OUT / "demo_808_glide_after.wav"
    sb, sr = read_mono_wav(wav_b)
    sa, sr_a = read_mono_wav(wav_a)
    write_mono_wav_24(wav_b, sb, sr, EVIDENCE_PEAK_DBFS)
    write_mono_wav_24(wav_a, sa, sr_a, EVIDENCE_PEAK_DBFS)
    sb, sr = read_mono_wav(wav_b)
    sa, _ = read_mono_wav(wav_a)

    seg_b = scale_to_peak_dbfs(time_window(sb, sr, GLIDE_WINDOW_START_S, GLIDE_WINDOW_END_S), EVIDENCE_PEAK_DBFS)
    seg_a = scale_to_peak_dbfs(time_window(sa, sr, GLIDE_WINDOW_START_S, GLIDE_WINDOW_END_S), EVIDENCE_PEAK_DBFS)
    freqs = np.fft.rfftfreq(len(seg_b), 1.0 / sr)
    db_b = rfft_amplitude_dbfs(seg_b)
    db_a = rfft_amplitude_dbfs(seg_a)
    delta_db = db_a - db_b

    fig, axes = plt.subplots(3, 1, figsize=(9, 9), dpi=120, gridspec_kw={"height_ratios": [2, 1, 1]})
    ax = axes[0]
    ax.plot(freqs, db_b, linewidth=1.0, label="before (legacy 808)", alpha=0.9)
    ax.plot(freqs, db_a, linewidth=1.0, label="after (OS glide + interp drive)", alpha=0.9)
    ax.axvspan(60, 180, color="#d94a4a", alpha=0.12, label="fund 60–180 Hz")
    ax.axvspan(6000, 20000, color="#9b59b6", alpha=0.15, label="alias gate >6 kHz")
    ax.set_xlim(40, 20000)
    ax.set_xscale("log")
    ax.set_ylim(-85, EVIDENCE_PEAK_DBFS + 6)
    ax.set_ylabel("Magnitude (dBFS)")
    ax.set_title("MIKE808_GLIDE — HF vs fundamental (pass 4, first 350 ms)")
    ax.legend(loc="upper right", fontsize=8)
    ax.grid(True, alpha=0.3, which="both")

    ax2 = axes[1]
    m = (freqs >= 80) & (freqs <= 20000)
    ax2.plot(freqs[m], delta_db[m], color="#2c3e50", linewidth=0.9)
    ax2.axhline(0.0, color="#888", linewidth=0.6)
    ax2.axvspan(6000, 20000, color="#9b59b6", alpha=0.12)
    gate_delta = delta.get(GATE_METRIC, float("nan"))
    ax2.set_title(f"Δ after−before spectrum (dB) — gate metric Δ = {gate_delta:+.2f} dB")
    ax2.set_xlim(40, 20000)
    ax2.set_xscale("log")
    ax2.set_ylabel("Δ dBFS")
    ax2.set_ylim(-12, 12)
    ax2.grid(True, alpha=0.3, which="both")

    t_b = np.arange(len(seg_b)) / sr + GLIDE_WINDOW_START_S
    t_a = np.arange(len(seg_a)) / sr + GLIDE_WINDOW_START_S
    ax3 = axes[2]
    ax3.plot(t_b * 1000.0, seg_b, linewidth=0.7, label="before", alpha=0.85)
    ax3.plot(t_a * 1000.0, seg_a, linewidth=0.7, label="after", alpha=0.85)
    ax3.axvline(120.0, color="#e67e22", linestyle="--", linewidth=0.8, label="glide end 120 ms")
    ax3.set_xlabel("Time (ms)")
    ax3.set_ylabel("Amplitude")
    ax3.set_title("Glide onset waveform (0–350 ms)")
    ax3.legend(loc="upper right", fontsize=8)
    ax3.grid(True, alpha=0.3)

    fig.tight_layout()
    fig.savefig(OUT / "demo_808_glide_before_after_spectrum.png")
    plt.close(fig)


if __name__ == "__main__":
    main()