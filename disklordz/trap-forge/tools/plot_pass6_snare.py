#!/usr/bin/env python3
"""Pass 6: snare HF alias metrics + attack-window spectrum (pass-5 ref vs 4× OS)."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
OUT = REPO / "docs" / "elite-pass" / "TrapForge" / "pass6-snare-anti-alias"

ATTACK_START_S = 0.0
ATTACK_END_S = 0.08
EVIDENCE_PEAK_DBFS = -0.5
GATE_METRIC = "snare_alias_above_4k_norm_db"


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


def spectrum_dbfs_attack(samples: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    seg = scale_to_peak_dbfs(attack_window(samples, sr), EVIDENCE_PEAK_DBFS)
    freqs = np.fft.rfftfreq(len(seg), 1.0 / sr)
    return freqs, rfft_amplitude_dbfs(seg)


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
    before44 = json.loads((OUT / "before_measure_44100.json").read_text())
    after44 = json.loads((OUT / "after_measure_44100.json").read_text())

    numeric_delta_keys = [
        GATE_METRIC,
        "snare_body_vs_alias_above_4k_db",
        "snare_wire_peak_prominence_1p5_4k_db",
        "snare_band_wire_1p5_4k_dbfs",
        "snare_band_hiss_above_8k_dbfs",
        "snare_onset_max_jump_normalized",
        "kick_alias_above_8k_vs_fund_db",
        "glide_alias_above_6k_vs_fund_db",
        "estimated_cpu_pct_48k_512_one_voice",
        "snare_only_cpu_pct_48k_512",
    ]
    delta = {
        k: float(after[k]) - float(before[k])
        for k in numeric_delta_keys
        if k in before and k in after
    }
    delta44 = {
        GATE_METRIC: float(after44[GATE_METRIC]) - float(before44[GATE_METRIC]),
        "snare_body_vs_alias_above_4k_db": float(after44["snare_body_vs_alias_above_4k_db"])
        - float(before44["snare_body_vs_alias_above_4k_db"]),
    }

    metrics = {
        "plugin": "TRAP-FORGE",
        "pass": "6-snare-anti-alias",
        "sample_rate_hz": before["sample_rate_hz"],
        "buffer_samples": before["buffer"],
        "snare_attack_window_s": [ATTACK_START_S, ATTACK_END_S],
        "evidence_peak_dbfs_target": EVIDENCE_PEAK_DBFS,
        "primary_fix": "snare_4x_internal_synth_4x_interpolated_tx_drive",
        "gate_metric": GATE_METRIC,
        "measured": {
            "before": before,
            "after": after,
            "delta": delta,
            "sample_rate_44100": {"before": before44, "after": after44, "delta": delta44},
        },
        "notes": [
            "Before = pass-5 stack snare (base-rate synth + legacy per-sample tanh OS).",
            "After = 4× membrane/noise/filters + box downsample + 4× interpolated tanh drive.",
            "Kick / 808 paths unchanged from pass 5.",
        ],
    }
    (OUT / "metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    wav_b = OUT / "demo_snare_before.wav"
    wav_a = OUT / "demo_snare_after.wav"
    sb, sr = read_mono_wav(wav_b)
    sa, sr_a = read_mono_wav(wav_a)
    write_mono_wav_24(wav_b, sb, sr, EVIDENCE_PEAK_DBFS)
    write_mono_wav_24(wav_a, sa, sr_a, EVIDENCE_PEAK_DBFS)
    sb, sr = read_mono_wav(wav_b)
    sa, _ = read_mono_wav(wav_a)
    fb, db_b = spectrum_dbfs_attack(sb, sr)
    fa, db_a = spectrum_dbfs_attack(sa, sr)

    fig, axes = plt.subplots(1, 2, figsize=(11, 4.2), dpi=120)

    ax = axes[0]
    ax.plot(fb, db_b, linewidth=1.1, color="#c44e52", label="before (pass-5 ref)", alpha=0.95)
    ax.plot(fa, db_a, linewidth=1.1, color="#2d7fc4", label="after (4× OS snare)", alpha=0.95)
    ax.axvspan(1500, 4000, color="#4a90d9", alpha=0.12, label="wire 1.5–4 kHz")
    ax.axvspan(4000, 12000, color="#888", alpha=0.08, label="> 4 kHz (alias gate band)")
    ax.axhline(EVIDENCE_PEAK_DBFS, color="#333", linestyle=":", linewidth=0.6)
    ax.set_xlim(80, 12000)
    y_lo = min(float(np.min(db_b)), float(np.min(db_a))) - 3
    ax.set_ylim(max(-78, y_lo), EVIDENCE_PEAK_DBFS + 6)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dBFS, 0–80 ms @ −0.5 dBFS peak)")
    ax.set_title("SOUTHSIDE_SNARE attack spectrum")
    ax.legend(loc="upper right", fontsize=7)
    ax.grid(True, alpha=0.3)

    ax2 = axes[1]
    metrics_text = [
        f"{GATE_METRIC}",
        f"  48 kHz: {before[GATE_METRIC]:.2f} → {after[GATE_METRIC]:.2f} dB (Δ {delta[GATE_METRIC]:+.2f})",
        f"  44.1 kHz: {before44[GATE_METRIC]:.2f} → {after44[GATE_METRIC]:.2f} dB",
        f"snare_body_vs_alias_above_4k_db: {delta['snare_body_vs_alias_above_4k_db']:+.2f} dB",
        f"wire prominence: {before['snare_wire_peak_prominence_1p5_4k_db']:.1f} → "
        f"{after['snare_wire_peak_prominence_1p5_4k_db']:.1f} dB",
        f"snare_only_cpu @ 48 kHz: {before['snare_only_cpu_pct_48k_512']:.1f}% → "
        f"{after['snare_only_cpu_pct_48k_512']:.1f}%",
    ]
    ax2.axis("off")
    ax2.text(0.02, 0.95, "\n".join(metrics_text), va="top", family="monospace", fontsize=9)
    ax2.set_title("Measured gate (offline)")

    fig.tight_layout()
    fig.savefig(OUT / "pass6_snare_alias_plot.png")
    plt.close(fig)


if __name__ == "__main__":
    main()