#!/usr/bin/env python3
"""Pass 2: snare spectral metrics + dBFS spectrum (shared peak scale, 0–80 ms window)."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[3]
OUT = REPO / "docs" / "elite-pass" / "TrapForge" / "pass2-snare-spectral"

ATTACK_START_S = 0.0
ATTACK_END_S = 0.08
EVIDENCE_PEAK_DBFS = -0.5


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


def rfft_amplitude_dbfs(seg: np.ndarray) -> tuple[np.ndarray, float]:
    """One-sided amplitude spectrum in dBFS (seg already peak-normalized in time)."""
    win = np.hanning(len(seg))
    spec = np.fft.rfft(seg * win)
    window_sum = float(np.sum(win))
    # Match parseval: single-sided bin amplitude for a -0.5 dBFS time peak stays <= 0 dBFS.
    norm = window_sum / 2.0
    mag = np.abs(spec) / max(norm, 1e-12)
    return mag, window_sum


def spectrum_dbfs_attack(samples: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    seg = scale_to_peak_dbfs(attack_window(samples, sr), EVIDENCE_PEAK_DBFS)
    mag, _ = rfft_amplitude_dbfs(seg)
    freqs = np.fft.rfftfreq(len(seg), 1.0 / sr)
    dbfs = 20.0 * np.log10(np.maximum(mag, 1e-12))
    return freqs, dbfs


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


def band_rms_dbfs(samples: np.ndarray, sr: int, lo: float, hi: float) -> float:
    seg = scale_to_peak_dbfs(attack_window(samples, sr), EVIDENCE_PEAK_DBFS)
    mag, _ = rfft_amplitude_dbfs(seg)
    freqs = np.fft.rfftfreq(len(seg), 1.0 / sr)
    m = (freqs >= lo) & (freqs <= hi)
    energy = float((mag[m] ** 2).sum())
    if energy <= 1e-24:
        return -120.0
    rms = np.sqrt(energy) / len(seg)
    return 20.0 * np.log10(max(rms, 1e-12))


def main() -> None:
    before = json.loads((OUT / "before_measure.json").read_text())
    after = json.loads((OUT / "after_measure.json").read_text())

    numeric_delta_keys = [
        "snare_peak_dbfs",
        "snare_band_body_200hz_dbfs",
        "snare_band_wire_1p5_4k_dbfs",
        "snare_band_hiss_above_8k_dbfs",
        "snare_wire_peak_prominence_1p5_4k_db",
        "snare_alias_above_4k_norm_db",
        "snare_onset_max_jump_normalized",
        "estimated_cpu_pct_48k_512_one_voice",
        "snare_only_cpu_pct_48k_512",
    ]
    delta = {
        k: float(after[k]) - float(before[k])
        for k in numeric_delta_keys
        if k in before and k in after
    }

    metrics = {
        "plugin": "TRAP-FORGE",
        "pass": "2-snare-spectral",
        "sample_rate_hz": before["sample_rate_hz"],
        "buffer_samples": before["buffer"],
        "snare_attack_window_s": [ATTACK_START_S, ATTACK_END_S],
        "evidence_peak_dbfs_target": EVIDENCE_PEAK_DBFS,
        "primary_fix": "phonk_wire_resonance_snap_transient",
        "measured": {"before": before, "after": after, "delta": delta},
        "notes": [
            "Band RMS values are measured on the 0–80 ms attack window, scaled to −0.5 dBFS peak before FFT.",
            "snare_wire_peak_prominence_1p5_4k_db is wire-band peak vs 450–950 Hz mean (dB); flat noise stays near 0.",
            "Spectrum PNG: Hann window, magnitude / (sum(window)/2), then 20·log10 → dBFS; fixed y-axis.",
            "demo_snare_*.wav files are re-encoded at exactly −0.5 dBFS peak (24-bit PCM) after measure; JUCE export was ~0.3 dB hot.",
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

    fig, ax = plt.subplots(figsize=(9, 4.5), dpi=120)
    ax.plot(fb, db_b, linewidth=1.0, label="before (legacy flat noise)", alpha=0.9)
    ax.plot(fa, db_a, linewidth=1.0, label="after (BP wire + snap)", alpha=0.9)
    ax.axvspan(1500, 4000, color="#4a90d9", alpha=0.12, label="wire 1.5–4 kHz")
    ax.axvspan(160, 240, color="#d94a4a", alpha=0.1, label="body ~200 Hz")
    ax.axhline(EVIDENCE_PEAK_DBFS, color="#333", linestyle=":", linewidth=0.6)
    ax.set_xlim(80, 12000)
    ax.set_ylim(-72, EVIDENCE_PEAK_DBFS + 6)
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dBFS, 0–80 ms @ −0.5 dBFS peak)")
    ax.set_title("SOUTHSIDE_SNARE — wire resonance vs flat noise (pass 2)")
    ax.legend(loc="upper right", fontsize=8)
    ax.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(OUT / "demo_snare_before_after_spectrum.png")
    plt.close(fig)


if __name__ == "__main__":
    main()