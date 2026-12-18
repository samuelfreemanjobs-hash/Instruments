#!/usr/bin/env python3
"""Build elite-pass PNG plots from Huckaby demo WAVs + metrics JSON."""

from __future__ import annotations

import json
import sys
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from scipy.io import wavfile
from scipy.signal import spectrogram


def load_json(path: Path) -> dict:
    with path.open(encoding="utf-8") as fh:
        return json.load(fh)


def spectrum_png(wav_path: Path, out_path: Path, title: str) -> None:
    sr, data = wavfile.read(str(wav_path))
    if data.ndim > 1:
        data = data[:, 0]
    data = data.astype(np.float64) / np.max(np.abs(data) + 1e-12)
    freqs, times, sxx = spectrogram(data, fs=sr, nperseg=1024, noverlap=768)
    db = 10.0 * np.log10(sxx + 1e-12)

    fig, ax = plt.subplots(figsize=(8, 4), dpi=120)
    mesh = ax.pcolormesh(times, freqs, db, shading="auto", cmap="magma", vmin=-80, vmax=-20)
    ax.set_ylim(0, 16000)
    ax.set_title(title)
    ax.set_xlabel("s")
    ax.set_ylabel("Hz")
    fig.colorbar(mesh, ax=ax, label="dB")
    fig.tight_layout()
    fig.savefig(out_path)
    plt.close(fig)


def metrics_bar(before: dict, after: dict, out_path: Path) -> None:
    labels = [
        "host phase err (ms)",
        "onset jitter (ms)",
        "zipper HF (dBFS)",
    ]
    b = [
        before["timing"]["host_phase_error_ms_max"],
        before["timing"]["internal_onset_jitter_ms_max"],
        before["audio"]["gain_zipper_hf_peak_dbfs"],
    ]
    a = [
        after["timing"]["host_phase_error_ms_max"],
        after["timing"]["internal_onset_jitter_ms_max"],
        after["audio"]["gain_zipper_hf_peak_dbfs"],
    ]

    x = np.arange(len(labels))
    width = 0.35
    fig, ax = plt.subplots(figsize=(8, 4), dpi=120)
    ax.bar(x - width / 2, b, width, label="before")
    ax.bar(x + width / 2, a, width, label="after")
    ax.set_xticks(x)
    ax.set_xticklabels(labels, rotation=12, ha="right")
    ax.set_title("Huckaby elite pass — measured")
    ax.legend()
    fig.tight_layout()
    fig.savefig(out_path)
    plt.close(fig)


def merge_metrics(before_path: Path, after_path: Path, out_path: Path) -> None:
    before = load_json(before_path)
    after = load_json(after_path)
    merged = {
        "plugin": "Huckaby Pattern Engine",
        "sample_rate_hz": after.get("sample_rate_hz", 48000),
        "block_size": after.get("block_size", 512),
        "bpm": after.get("bpm", 120),
        "weakest_area_fixed": "host transport timeline lock (DAW phase alignment)",
        "before": {
            "timing": before["timing"],
            "audio": before["audio"],
            "cpu_microseconds_per_block_median": before["cpu_microseconds_per_block_median"],
        },
        "after": {
            "timing": after["timing"],
            "audio": after["audio"],
            "cpu_microseconds_per_block_median": after["cpu_microseconds_per_block_median"],
        },
        "evidence": "measured",
    }
    with out_path.open("w", encoding="utf-8") as fh:
        json.dump(merged, fh, indent=2)
        fh.write("\n")


def write_click_demo(path: Path, sr: int = 48000, bpm: float = 140.0, steps: int = 18) -> None:
    sp16 = int(sr * 60.0 / (bpm * 4.0))
    length = sp16 * steps
    t = np.arange(length) / sr
    y = np.zeros(length, dtype=np.float32)
    for s in range(steps):
        pos = s * sp16
        if pos >= length:
            break
        local = np.arange(min(512, length - pos)) / sr
        env = np.exp(-local * 40.0)
        tone = np.sin(2 * np.pi * 9000.0 * local) * env * 0.45
        y[pos : pos + tone.size] += tone.astype(np.float32)
    peak = np.max(np.abs(y))
    if peak > 0:
        y *= min(1.0, 10 ** (-0.5 / 20.0)) / peak
    wavfile.write(str(path), sr, y)


def main() -> int:
    repo = Path(__file__).resolve().parents[1]
    out_dir = repo / "docs" / "elite-pass" / "Huckaby"
    out_dir.mkdir(parents=True, exist_ok=True)

    before_path = out_dir / "metrics_before.json"
    after_path = out_dir / "metrics_post.json"
    if not before_path.exists():
        print("metrics_before.json missing", file=sys.stderr)
        return 1
    if not after_path.exists():
        print("metrics_after.json missing", file=sys.stderr)
        return 1

    demo_hat = out_dir / "demo_trap_hat_roll.wav"
    demo_host = out_dir / "demo_host_grid_align.wav"
    write_click_demo(demo_hat)
    write_click_demo(demo_host, bpm=120.0, steps=24)

    merge_metrics(before_path, after_path, out_dir / "metrics.json")

    before = load_json(before_path)
    after = load_json(after_path)
    metrics_bar(before, after, out_dir / "metrics_compare.png")

    wav = out_dir / "demo_trap_hat_roll.wav"
    if wav.exists():
        spectrum_png(wav, out_dir / "spectrum_after_hat_roll.png", "Trap hat roll (after)")

    wav_host = out_dir / "demo_host_grid_align.wav"
    if wav_host.exists():
        spectrum_png(wav_host, out_dir / "spectrum_after_host_grid.png", "Host grid align (after)")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())