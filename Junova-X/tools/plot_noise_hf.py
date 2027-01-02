#!/usr/bin/env python3
"""DCO noise HF A/B — SR-aware LP vs fixed 0.08 (pass #8)."""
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
        n = wf.getnframes()
        raw = wf.readframes(n)
        data = np.array(struct.unpack(f"<{len(raw) // 2}h", raw), dtype=np.float64) / 32768.0
        if wf.getnchannels() > 1:
            data = data.reshape(-1, wf.getnchannels())[:, 0]
    return data, sr


def band_ratio_db(x: np.ndarray, sr: int, lo_hf: float, hi_hf: float, lo_mid: float, hi_mid: float) -> float:
    use = min(len(x), min(16384, int(sr * 1.5)))
    seg = x[-use:]
    win = 0.5 - 0.5 * np.cos(2.0 * math.pi * np.arange(use) / (use - 1))
    spec = np.abs(np.fft.rfft(seg * win))
    freqs = np.fft.rfftfreq(use, 1.0 / sr)

    def rms_band(lo: float, hi: float) -> float:
        m = (freqs >= lo) & (freqs < hi)
        if not np.any(m):
            return 1e-12
        return float(np.sqrt(np.mean(spec[m] ** 2))) + 1e-12

    return 20.0 * math.log10(rms_band(lo_hf, hi_hf) / rms_band(lo_mid, hi_mid))


def main() -> None:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    metrics: dict = {
        "stimulus": "noise_only note_on C4 dcoNoise=100 filter_open chorus_off",
        "hf_band_hz": [6500, 16000],
        "mid_band_hz": [400, 2500],
        "legacy_noise_lp": "fixed_0.08_per_sample",
        "ship_noise_lp_hz": 360,
        "rates_hz": {},
    }

    for label, sr in [("44k1", 44100), ("48k", 48000), ("96k", 96000)]:
        b_path = out_dir / f"noise-{label}-before.wav"
        a_path = out_dir / f"noise-{label}-after.wav"
        if not b_path.exists() or not a_path.exists():
            continue
        xb, sr_b = load_mono(b_path)
        xa, sr_a = load_mono(a_path)
        assert sr_b == sr == sr_a
        before = band_ratio_db(xb, sr, 6500, 16000, 400, 2500)
        after = band_ratio_db(xa, sr, 6500, 16000, 400, 2500)
        metrics["rates_hz"][str(sr)] = {
            "hf_mid_ratio_db_before": before,
            "hf_mid_ratio_db_after": after,
            "improvement_db": before - after,
        }

    (out_dir / "noise-hf-metrics.json").write_text(json.dumps(metrics, indent=2) + "\n")

    lines = [f"ship_noise_lp_hz={metrics['ship_noise_lp_hz']}", f"legacy={metrics['legacy_noise_lp']}"]
    for sr_s, row in metrics["rates_hz"].items():
        lines.append(
            f"sr={sr_s} ratio_before={row['hf_mid_ratio_db_before']:.4f}"
            f" after={row['hf_mid_ratio_db_after']:.4f} improvement={row['improvement_db']:.4f}"
        )
    (out_dir / "noise-hf-metrics.txt").write_text("\n".join(lines) + "\n")

    fig, axes = plt.subplots(1, 3, figsize=(12, 3.5), sharey=True)
    for ax, (label, sr) in zip(axes, [("44.1 kHz", 44100), ("48 kHz", 48000), ("96 kHz", 96000)]):
        b_path = out_dir / f"noise-{label.replace(' ', '').replace('.', '')}-before.wav"
        # filenames use 44k1 not 441khz
        tag = {44100: "44k1", 48000: "48k", 96000: "96k"}[sr]
        b_path = out_dir / f"noise-{tag}-before.wav"
        a_path = out_dir / f"noise-{tag}-after.wav"
        if not a_path.exists():
            continue
        xa, _ = load_mono(a_path)
        xb, _ = load_mono(b_path)
        use = min(len(xa), 16384)
        freqs = np.fft.rfftfreq(use, 1.0 / sr)
        def spec_db(x):
            seg = x[-use:]
            win = 0.5 - 0.5 * np.cos(2.0 * math.pi * np.arange(use) / (use - 1))
            s = 20 * np.log10(np.abs(np.fft.rfft(seg * win)) + 1e-12)
            return freqs, s
        f1, s1 = spec_db(xb)
        f2, s2 = spec_db(xa)
        ax.plot(f1, s1, alpha=0.7, label="legacy 0.08", linewidth=0.8)
        ax.plot(f2, s2, alpha=0.9, label="SR-aware 360 Hz", linewidth=0.8)
        ax.set_title(label)
        ax.set_xlim(200, min(20000, sr * 0.45))
        ax.set_ylim(-100, -20)
        ax.set_xlabel("Hz")
    axes[0].set_ylabel("dB (linear FFT mag)")
    axes[-1].legend(loc="upper right", fontsize=7)
    fig.tight_layout()
    fig.savefig(out_dir / "noise-hf-spectrum.png", dpi=140)
    plt.close(fig)


if __name__ == "__main__":
    main()