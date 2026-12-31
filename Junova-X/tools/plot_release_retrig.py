#!/usr/bin/env python3
"""Poly release-tail same-note hit: filter attack brightness (4th harmonic proxy)."""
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
        raw = wf.readframes(wf.getnframes())
        data = np.array(struct.unpack(f"<{len(raw)//2}h", raw), dtype=np.float64) / 32768.0
        if wf.getnchannels() > 1:
            data = data.reshape(-1, wf.getnchannels())[:, 0]
    return data, sr


def attack_hf_db(buf: np.ndarray, sr: int, fund_hz: float, onset_sec: float, win_ms: float = 35.0) -> float:
    i0 = int(onset_sec * sr)
    win = max(256, int(win_ms * 0.001 * sr))
    if i0 + win >= len(buf):
        return -120.0
    seg = buf[i0 : i0 + win]
    t = np.arange(len(seg), dtype=np.float64)
    w0 = 2.0 * math.pi * fund_hz / sr
    fund = np.sum(seg * np.cos(w0 * t))
    hf = np.sum(seg * np.cos(4.0 * w0 * t))
    return float(20.0 * math.log10(abs(hf) / (abs(fund) + 1e-9) + 1e-12))


def main() -> int:
    out_dir = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    onset_sec = float(sys.argv[2]) if len(sys.argv) > 2 else 0.22
    fund_hz = 440.0 * (2.0 ** ((60 - 69) / 12.0))
    before_p = out_dir / "release-retrig-filt-before.wav"
    after_p = out_dir / "release-retrig-filt-after.wav"
    if not before_p.is_file() or not after_p.is_file():
        print("missing release-retrig wavs", file=sys.stderr)
        return 1

    before, sr = load_mono(before_p)
    after, _ = load_mono(after_p)
    hf_b = attack_hf_db(before, sr, fund_hz, onset_sec)
    hf_a = attack_hf_db(after, sr, fund_hz, onset_sec)

    fig, axes = plt.subplots(2, 1, figsize=(10, 6), dpi=120, sharex=True)
    t = np.arange(len(before)) / sr
    t0 = max(0, int((onset_sec - 0.15) * sr))
    t1 = min(len(before), int((onset_sec + 0.35) * sr))
    axes[0].plot(t[t0:t1], before[t0:t1], label="before (no filt retrigger)", alpha=0.9)
    axes[0].plot(t[t0:t1], after[t0:t1], label="after (filt noteOn)", alpha=0.85)
    axes[0].axvline(onset_sec, color="0.5", linestyle="--")
    axes[0].set_ylabel("amplitude")
    axes[0].legend(loc="upper right")
    axes[0].set_title("Release-tail retrigger @ {:.2f} s (HF proxy {:.1f} → {:.1f} dB)".format(onset_sec, hf_b, hf_a))

    nfft = 4096
    seg_b = before[int(onset_sec * sr) : int(onset_sec * sr) + nfft]
    seg_a = after[int(onset_sec * sr) : int(onset_sec * sr) + nfft]
    if len(seg_b) >= 512 and len(seg_a) >= 512:
        freqs = np.fft.rfftfreq(nfft, 1.0 / sr)
        spec_b = 20.0 * np.log10(np.maximum(np.abs(np.fft.rfft(seg_b * np.hanning(len(seg_b)), n=nfft)), 1e-12))
        spec_a = 20.0 * np.log10(np.maximum(np.abs(np.fft.rfft(seg_a * np.hanning(len(seg_a)), n=nfft)), 1e-12))
        axes[1].plot(freqs, spec_b, label="before", alpha=0.85)
        axes[1].plot(freqs, spec_a, label="after", alpha=0.85)
        axes[1].set_xlim(80, 8000)
        axes[1].set_xlabel("frequency (Hz)")
        axes[1].set_ylabel("magnitude (dB)")
        axes[1].legend(loc="upper right")
        axes[1].grid(True, alpha=0.25)

    fig.tight_layout()
    fig.savefig(out_dir / "release-retrig-spectrum.png")
    plt.close(fig)

    metrics = {
        "onset_sec": onset_sec,
        "second_attack_hf_vs_fund_db_before": hf_b,
        "second_attack_hf_vs_fund_db_after": hf_a,
        "hf_improvement_db": hf_a - hf_b,
        "sr": sr,
    }
    (out_dir / "release-retrig-filt-metrics.json").write_text(json.dumps(metrics, indent=2))
    print("release_retrig_plot ok improvement_db=", metrics["hf_improvement_db"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())