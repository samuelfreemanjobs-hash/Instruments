#!/usr/bin/env python3
"""Pass 3: kick HF alias metrics + dBFS spectrum (0–120 ms attack, delta panel)."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
OUT = REPO / "docs" / "elite-pass" / "TrapForge" / "pass3-kick-anti-alias"

ATTACK_START_S = 0.0
ATTACK_END_S = 0.12
EVIDENCE_PEAK_DBFS = -0.5
GATE_METRIC = "kick_alias_above_8k_vs_fund_db"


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


def attack_window(samples: np.ndarray, sr: int) -> np.ndarray:
    i0 = int(ATTACK_START_S * sr)
    i1 = int(ATTACK_END_S * sr)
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
        "kick_peak_dbfs",
        GATE_METRIC,
        "kick_max_sample_jump",
        "snare_peak_dbfs",
        "snare_band_body_200hz_dbfs",
        "estimated_cpu_pct_48k_512_one_voice",
        "kick_only_cpu_pct_48k_512",
    ]
    delta = {
        k: float(after[k]) - float(before[k])
        for k in numeric_delta_keys
        if k in before and k in after
    }

    metrics = {
        "plugin": "TRAP-FORGE",
        "pass": "3-kick-anti-alias",
        "sample_rate_hz": before["sample_rate_hz"],
        "buffer_samples": before["buffer"],
        "kick_attack_window_s": [ATTACK_START_S, ATTACK_END_S],
        "evidence_peak_dbfs_target": EVIDENCE_PEAK_DBFS,
        "primary_fix": "kick_4x_os_synth_4x_interpolated_tx_drive",
        "gate_metric": GATE_METRIC,
        "measured": {"before": before, "after": after, "delta": delta},
        "notes": [
            "Before kick = pass-2 stack legacy renderer (naive osc + per-sample tanh OS).",
            "After kick = 4× internal osc + beater LP + 4× interpolated tanh drive.",
            f"Gate: {GATE_METRIC} more negative = less >8 kHz energy vs 40–200 Hz fund (full render).",
            "Spectrum: Hann, mag/(sum(win)/2), 0–120 ms @ −0.5 dBFS peak; shared y-axis.",
        ],
    }
    (OUT / "metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    wav_b = OUT / "demo_kick_before.wav"
    wav_a = OUT / "demo_kick_after.wav"
    sb, sr = read_mono_wav(wav_b)
    sa, sr_a = read_mono_wav(wav_a)
    write_mono_wav_24(wav_b, sb, sr, EVIDENCE_PEAK_DBFS)
    write_mono_wav_24(wav_a, sa, sr_a, EVIDENCE_PEAK_DBFS)
    sb, sr = read_mono_wav(wav_b)
    sa, _ = read_mono_wav(wav_a)

    seg_b = scale_to_peak_dbfs(attack_window(sb, sr), EVIDENCE_PEAK_DBFS)
    seg_a = scale_to_peak_dbfs(attack_window(sa, sr), EVIDENCE_PEAK_DBFS)
    freqs = np.fft.rfftfreq(len(seg_b), 1.0 / sr)
    db_b = rfft_amplitude_dbfs(seg_b)
    db_a = rfft_amplitude_dbfs(seg_a)
    delta_db = db_a - db_b

    fig, axes = plt.subplots(2, 1, figsize=(9, 7), dpi=120, gridspec_kw={"height_ratios": [2, 1]})
    ax = axes[0]
    ax.plot(freqs, db_b, linewidth=1.0, label="before (legacy kick)", alpha=0.9)
    ax.plot(freqs, db_a, linewidth=1.0, label="after (OS kick + interp drive)", alpha=0.9)
    ax.axvspan(40, 200, color="#d94a4a", alpha=0.12, label="fund 40–200 Hz")
    ax.axvspan(8000, 20000, color="#9b59b6", alpha=0.15, label="alias gate >8 kHz")
    ax.axhline(EVIDENCE_PEAK_DBFS, color="#333", linestyle=":", linewidth=0.6)
    ax.set_xlim(30, 20000)
    ax.set_xscale("log")
    ax.set_ylim(-78, EVIDENCE_PEAK_DBFS + 6)
    ax.set_ylabel("Magnitude (dBFS)")
    ax.set_title("METRO_THUMP_KICK — HF vs fundamental (pass 3)")
    ax.legend(loc="upper right", fontsize=8)
    ax.grid(True, alpha=0.3, which="both")

    ax2 = axes[1]
    m = (freqs >= 80) & (freqs <= 20000)
    ax2.plot(freqs[m], delta_db[m], color="#2c3e50", linewidth=0.9)
    ax2.axhline(0.0, color="#888", linewidth=0.6)
    ax2.axvspan(8000, 20000, color="#9b59b6", alpha=0.12)
    gate_delta = delta.get(GATE_METRIC, float("nan"))
    ax2.set_title(f"Δ after−before (dB) — gate metric Δ = {gate_delta:+.2f} dB")
    ax2.set_xlim(30, 20000)
    ax2.set_xscale("log")
    ax2.set_xlabel("Frequency (Hz)")
    ax2.set_ylabel("Δ dBFS")
    ax2.set_ylim(-12, 12)
    ax2.grid(True, alpha=0.3, which="both")

    fig.tight_layout()
    fig.savefig(OUT / "demo_kick_before_after_spectrum.png")
    plt.close(fig)


if __name__ == "__main__":
    main()