#!/usr/bin/env python3
"""Metrics + spectrum for Memphis Grit dry-path latency / mix coherence elite pass."""
from __future__ import annotations

import argparse
import json
import wave
from pathlib import Path

import numpy as np

try:
    import matplotlib.pyplot as plt
except ImportError:
    plt = None


def read_wav_mono(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        nch = wf.getnchannels()
        n = wf.getnframes()
        raw = wf.readframes(n)
    data = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    if nch > 1:
        data = data.reshape(-1, nch)[:, 0]
    return data, sr


def spectrum_db(x: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = min(len(x), sr * 2)
    x = x[:n]
    win = np.hanning(len(x))
    spec = np.fft.rfft(x * win)
    freqs = np.fft.rfftfreq(len(x), 1.0 / sr)
    mag = np.abs(spec) / (np.sum(win) * 0.5 + 1e-12)
    return freqs, 20.0 * np.log10(mag + 1e-15)


def rms_dbfs(x: np.ndarray) -> float:
    if x.size == 0:
        return -120.0
    return 20.0 * np.log10(float(np.sqrt(np.mean(x**2))) + 1e-15)


def bin_db_at(freqs: np.ndarray, mag_db: np.ndarray, f0: float, half_width_hz: float = 8.0) -> float:
    band = (freqs >= f0 - half_width_hz) & (freqs <= f0 + half_width_hz)
    if not np.any(band):
        return -120.0
    return float(np.max(mag_db[band]))


def mix_half_metrics(x: np.ndarray, sr: int, tone_hz: float = 1547.0) -> dict[str, float]:
    tail = x[int(2.0 * sr) :]
    freqs, mag_db = spectrum_db(tail, sr)
    win = np.hanning(len(tail))
    spec = np.fft.rfft(tail * win)
    freqs_r = np.fft.rfftfreq(len(tail), 1.0 / sr)
    band = (freqs_r >= 1200.0) & (freqs_r <= 2000.0)
    mid_lin = np.abs(spec[band]) / (np.sum(win) * 0.5 + 1e-12)
    return {
        "mix_half_rms_dbfs": rms_dbfs(tail),
        "mix_half_tone_peak_dbfs": bin_db_at(freqs, mag_db, tone_hz),
        "mix_half_midband_rms_dbfs": 20.0 * np.log10(float(np.sqrt(np.mean(mid_lin**2))) + 1e-15),
    }


def mix_sweep_partial_metrics(x: np.ndarray, sr: int) -> dict[str, float]:
    """Param-sweep fixture: mix ~0.45–0.55 around t≈1.0 s (0.25–1.75 s ramp window)."""
    i0, i1 = int(0.85 * sr), int(1.15 * sr)
    seg = x[i0:i1]
    freqs, mag_db = spectrum_db(seg, sr)
    return {
        "mix_sweep_partial_rms_dbfs": rms_dbfs(seg),
        "mix_sweep_partial_220hz_peak_dbfs": bin_db_at(freqs, mag_db, 220.0),
    }


def main() -> int:
    p = argparse.ArgumentParser()
    p.add_argument("--mix-half-before", type=Path, required=True)
    p.add_argument("--mix-half-after", type=Path, required=True)
    p.add_argument("--sweep-before", type=Path, required=True)
    p.add_argument("--sweep-after", type=Path, required=True)
    p.add_argument("--out-png", type=Path, required=True)
    p.add_argument("--out-wave-png", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    args = p.parse_args()

    half_b, sr = read_wav_mono(args.mix_half_before)
    half_a, sr2 = read_wav_mono(args.mix_half_after)
    sweep_b, sr3 = read_wav_mono(args.sweep_before)
    sweep_a, sr4 = read_wav_mono(args.sweep_after)
    assert sr == sr2 == sr3 == sr4

    before = {}
    before.update(mix_half_metrics(half_b, sr))
    before.update(mix_sweep_partial_metrics(sweep_b, sr))
    after = {}
    after.update(mix_half_metrics(half_a, sr))
    after.update(mix_sweep_partial_metrics(sweep_a, sr))

    metrics = {
        "sample_rate": sr,
        "latency_samples_reported": 4,
        "before": before,
        "after": after,
        "delta_mix_half_tone_db": after["mix_half_tone_peak_dbfs"] - before["mix_half_tone_peak_dbfs"],
        "delta_mix_half_rms_db": after["mix_half_rms_dbfs"] - before["mix_half_rms_dbfs"],
        "delta_mix_half_midband_rms_db": after["mix_half_midband_rms_dbfs"]
        - before["mix_half_midband_rms_dbfs"],
        "delta_mix_sweep_partial_220hz_db": after["mix_sweep_partial_220hz_peak_dbfs"]
        - before["mix_sweep_partial_220hz_peak_dbfs"],
    }

    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")

    if plt is not None:
        tail_n = int(1.5 * sr)
        hb = half_b[-tail_n:]
        ha = half_a[-tail_n:]
        fb, mag_b = spectrum_db(hb, sr)
        fa, mag_a = spectrum_db(ha, sr)

        fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
        axes[0].plot(fb, mag_b, label="before (no dry delay)", alpha=0.85)
        axes[0].plot(fa, mag_a, label="after (latency-matched dry)", alpha=0.85)
        axes[0].set_ylabel("Magnitude (dB)")
        axes[0].set_title("Memphis Grit elite pass 5 — 1.547 kHz @ mix 0.5 (steady tail spectrum)")
        axes[0].legend(loc="upper right")
        axes[0].set_xlim(400, 4000)
        axes[0].axvline(1547, color="gray", linestyle=":", alpha=0.5)
        axes[0].grid(True, alpha=0.3)
        delta = mag_a - np.interp(fa, fb, mag_b)
        axes[1].plot(fa, delta, color="tab:green")
        axes[1].set_ylabel("Δ dB (after − before)")
        axes[1].set_xlabel("Frequency (Hz)")
        axes[1].grid(True, alpha=0.3)
        fig.tight_layout()
        args.out_png.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(args.out_png, dpi=140)
        plt.close(fig)

        t = np.arange(tail_n) / sr
        fig2, ax2 = plt.subplots(1, 1, figsize=(10, 3.5))
        ax2.plot(t, hb, label="before", alpha=0.8, linewidth=0.9)
        ax2.plot(t, ha, label="after", alpha=0.8, linewidth=0.9)
        ax2.set_xlabel("Time (s, tail window)")
        ax2.set_ylabel("Amplitude")
        ax2.set_title("Mix 0.5 coherence — waveform (last 1.5 s)")
        ax2.legend(loc="upper right")
        ax2.grid(True, alpha=0.3)
        fig2.tight_layout()
        args.out_wave_png.parent.mkdir(parents=True, exist_ok=True)
        fig2.savefig(args.out_wave_png, dpi=140)
        plt.close(fig2)

    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())