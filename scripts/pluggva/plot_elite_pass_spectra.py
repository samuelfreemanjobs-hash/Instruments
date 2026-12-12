#!/usr/bin/env python3
"""Generate before/after spectrum PNGs for Plugg VA elite pass evidence."""

from __future__ import annotations

import json
import struct
import wave
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

REPO = Path(__file__).resolve().parents[2]
ELITE_DIR = REPO / "PluggVA" / "Docs" / "elite-pass"


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        assert wf.getnchannels() == 1
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
    if wf.getsampwidth() == 2:
        samples = np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0
    else:
        raise ValueError(f"unsupported width in {path}")
    return samples, sr


def harmonic_alias_ratio_db(samples: np.ndarray, sr: int, f0: float) -> float:
    n = min(len(samples), 65536)
    seg = samples[-n:]
    win = np.hanning(n)
    mag = np.abs(np.fft.rfft(seg * win))
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    harm = 1e-12
    alias = 1e-12
    for i, h in enumerate(mag):
        hz = freqs[i]
        if hz < 40 or hz > sr * 0.48:
            continue
        near = any(abs(hz - k * f0) / max(k * f0, 1.0) < 0.03 for k in range(1, 19))
        if near:
            harm = max(harm, h)
        else:
            alias = max(alias, h)
    return float(20.0 * np.log10(harm / alias))


def spectrum_db(samples: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = min(len(samples), 65536)
    seg = samples[-n:]
    win = np.hanning(n)
    spec = np.fft.rfft(seg * win)
    mag = np.abs(spec) + 1e-12
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    return freqs, 20.0 * np.log10(mag)


def main() -> None:
    ELITE_DIR.mkdir(parents=True, exist_ok=True)
    pairs = [
        (
            "spectrum_drive_before_after.png",
            ELITE_DIR / "demo_before_drive_legacy_E5_mono.wav",
            ELITE_DIR / "demo_after_drive_oversampled_E5_mono.wav",
            "Before (legacy 1× tanh drive)",
            "After (2× oversampled drive)",
            "Plugg VA — E5 saw + drive 0.88",
            "inharmonic_suppression_db_legacy",
            "inharmonic_suppression_db_oversampled",
            "inharmonic suppression",
            (200, 18000),
        ),
        (
            "spectrum_filterzip_before_after.png",
            ELITE_DIR / "demo_before_filterzip_pluck_C4_mono.wav",
            ELITE_DIR / "demo_after_filterzip_pluck_C4_mono.wav",
            "Before (unsmoothed filter cutoff)",
            "After (3.5 ms cutoff slew)",
            "Plugg VA — C4 pluck, filt env 100%",
            "filter_env_hf_lf_margin_db_unsmoothed",
            "filter_env_hf_lf_margin_db_smoothed",
            "HF/LF margin",
            (80, 8000),
        ),
    ]

    metrics = {}
    metrics_path = ELITE_DIR / "measurements.json"
    if metrics_path.exists():
        metrics = json.loads(metrics_path.read_text())

    # Refresh drive ratios from WAVs (ground truth for committed artifacts).
    f0 = 329.63
    before_wav = ELITE_DIR / "demo_before_drive_legacy_E5_mono.wav"
    after_wav = ELITE_DIR / "demo_after_drive_oversampled_E5_mono.wav"
    if before_wav.exists() and after_wav.exists():
        b, srb = read_mono_wav(before_wav)
        a, _ = read_mono_wav(after_wav)
        metrics["harmonic_alias_ratio_db_legacy"] = harmonic_alias_ratio_db(b, srb, f0)
        metrics["harmonic_alias_ratio_db_oversampled"] = harmonic_alias_ratio_db(a, srb, f0)
        metrics_path.write_text(json.dumps(metrics, indent=2) + "\n")

    for (
        fname,
        before,
        after,
        before_label,
        after_label,
        title,
        key_b,
        key_a,
        metric_label,
        xlim,
    ) in pairs:
        if not before.exists() or not after.exists():
            continue
        fb, srb = read_mono_wav(before)
        fa, sra = read_mono_wav(after)
        assert srb == sra
        xb, yb = spectrum_db(fb, srb)
        xa, ya = spectrum_db(fa, sra)

        fig, ax = plt.subplots(figsize=(10, 5), dpi=120)
        ax.plot(xb, yb, label=before_label, color="#e45756", alpha=0.85)
        ax.plot(xa, ya, label=after_label, color="#4c78a8", alpha=0.85)
        ax.set_xlim(*xlim)
        ax.set_ylim(max(np.max(yb), np.max(ya)) - 80, np.max(yb) + 6)
        ax.set_xlabel("Frequency (Hz)")
        ax.set_ylabel("Magnitude (dB)")
        ax.set_title(title + " (offline measurement)")
        ax.grid(True, alpha=0.25)
        ax.legend(loc="upper right")
        if key_b in metrics and key_a in metrics:
            txt = (
                f"{metric_label}: {metrics[key_b]:.1f} dB → {metrics[key_a]:.1f} dB"
            )
            ax.text(0.02, 0.02, txt, transform=ax.transAxes, fontsize=9, va="bottom")
        out = ELITE_DIR / fname
        fig.tight_layout()
        fig.savefig(out)
        plt.close(fig)
        print(f"wrote {out}")


if __name__ == "__main__":
    main()