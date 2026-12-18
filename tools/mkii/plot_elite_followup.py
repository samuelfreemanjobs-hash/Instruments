#!/usr/bin/env python3
"""Linear magnitude spectra (dB) for follow-up evidence — no per-trace normalization."""
from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[2]
FS = 48000.0
NOTES = (36, 48, 60, 72, 84)
WINDOW_START = 0.35


def load_pcm(path: Path) -> np.ndarray:
    return np.fromfile(path, dtype=np.float32)


def spectrum_db(x: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << 15
    start = int(WINDOW_START * len(x))
    seg = x[start : start + n]
    if len(seg) < n:
        seg = np.pad(seg, (0, n - len(seg)))
    w = np.hanning(len(seg))
    spec = np.fft.rfft(seg * w)
    mag = np.abs(spec).astype(np.float64) + 1e-12
    db = 20.0 * np.log10(mag)
    freqs = np.fft.rfftfreq(len(seg), 1.0 / FS)
    return freqs, db


def plot_slug(slug: str, before_dir: Path, after_dir: Path, out_png: Path) -> None:
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, axes = plt.subplots(len(NOTES), 1, figsize=(10, 2.2 * len(NOTES)), sharex=True)
    if len(NOTES) == 1:
        axes = [axes]
    for ax, note in zip(axes, NOTES):
        fb = before_dir / slug / f"note_{note}.pcm"
        fa = after_dir / slug / f"note_{note}.pcm"
        if not fb.is_file() or not fa.is_file():
            ax.set_title(f"MIDI {note} — missing PCM")
            continue
        f0, db_b = spectrum_db(load_pcm(fb))
        _, db_a = spectrum_db(load_pcm(fa))
        ax.plot(f0, db_b, color="#c44e52", linewidth=0.7, label="before", alpha=0.9)
        ax.plot(f0, db_a, color="#4c72b0", linewidth=0.7, label="after", alpha=0.9)
        ax.set_xlim(30, FS * 0.5)
        ax.set_ylim(np.min([db_b, db_a]) - 3, np.max([db_b, db_a]) + 3)
        ax.set_ylabel("dB (linear mag)")
        ax.set_title(f"{slug} — MIDI {note}")
        ax.grid(True, alpha=0.3)
        ax.legend(loc="upper right", fontsize=8)
    axes[-1].set_xlabel("Hz")
    fig.suptitle(f"{slug}: inharmonic / alias bands share absolute dB scale", fontsize=11)
    fig.tight_layout()
    out_png.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(out_png, dpi=120)
    plt.close(fig)


def main() -> int:
    before_label = sys.argv[1] if len(sys.argv) > 1 else "followup-before"
    after_label = sys.argv[2] if len(sys.argv) > 2 else "followup-after"
    slugs = sys.argv[3:] if len(sys.argv) > 3 else [
        "cardo_got_wings_gfunk",
        "ensoniq_eps1_memphis_bass",
        "sh101_babyface_bass",
    ]
    base = REPO / "docs" / "nts1-mkii" / "evidence" / "elite-pass"
    before_dir = base / before_label
    after_dir = base / after_label
    plot_dir = base / "plots"
    for slug in slugs:
        plot_slug(slug, before_dir, after_dir, plot_dir / f"{slug}_followup.png")
        print(slug, "->", plot_dir / f"{slug}_followup.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())