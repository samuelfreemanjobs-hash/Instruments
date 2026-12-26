#!/usr/bin/env python3
"""Phonk 808 send-back metrics: onset click + sustained high-band energy (same window for A/B)."""

from __future__ import annotations

import argparse
import json
import math
import subprocess
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build" / "TrapLordSynthRenderCLI_artefacts" / "Release" / "TrapLordSynthRenderCLI"
SR = 44100
SUSTAIN_FRAC = (0.35, 0.55)
HIGHBAND_HZ = 400.0


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    import wave

    with wave.open(str(path), "rb") as wf:
        ch = wf.getnchannels()
        sw = wf.getsampwidth()
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
    if sw == 3:
        frame_bytes = sw * ch
        data = np.frombuffer(raw, dtype=np.uint8).reshape(-1, frame_bytes)
        left = data[:, 0:3]
        ints = (
            left[:, 0].astype(np.int32)
            | (left[:, 1].astype(np.int32) << 8)
            | (left[:, 2].astype(np.int32) << 16)
        )
        ints = np.where(ints >= 1 << 23, ints - (1 << 24), ints)
        x = ints.astype(np.float64) / float(1 << 23)
    elif sw == 2:
        ints = np.frombuffer(raw, dtype=np.int16)
        x = ints.astype(np.float64) / 32768.0
        if ch > 1:
            x = x.reshape(-1, ch)[:, 0]
    else:
        x = np.frombuffer(raw, dtype=np.float32).astype(np.float64)
        if ch > 1:
            x = x.reshape(-1, ch)[:, 0]
    return x, sr


def sustain_segment(x: np.ndarray) -> np.ndarray:
    a = int(SUSTAIN_FRAC[0] * len(x))
    b = int(SUSTAIN_FRAC[1] * len(x))
    return x[a:b]


def click_onset_db(x: np.ndarray, sr: int) -> float:
    thresh = 10.0 ** (-55.0 / 20.0)
    above = np.flatnonzero(np.abs(x) > thresh)
    if above.size == 0:
        return -120.0
    start = int(above[0])
    end = min(len(x) - 1, start + int(0.004 * sr))
    if end <= start + 1:
        return -120.0
    d = np.diff(x[start : end + 1])
    return 20.0 * math.log10(float(np.max(np.abs(d))) + 1e-12)


def spectrum_db(seg: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << int(math.ceil(math.log2(max(4096, len(seg)))))
    win = np.hanning(len(seg))
    spec = np.fft.rfft(seg * win, n=n)
    mag = np.abs(spec) + 1e-18
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    return freqs, 20.0 * np.log10(mag)


def highband_mean_db(seg: np.ndarray, sr: int) -> float:
    freqs, mag_db = spectrum_db(seg, sr)
    band = mag_db[freqs >= HIGHBAND_HZ]
    if band.size == 0:
        return -120.0
    return float(np.mean(band))


def highband_delta_db(before_seg: np.ndarray, after_seg: np.ndarray, sr: int) -> float:
    return highband_mean_db(after_seg, sr) - highband_mean_db(before_seg, sr)


def peak_dbfs(x: np.ndarray) -> float:
    return 20.0 * math.log10(float(np.max(np.abs(x))) + 1e-12)


def run_cli(args: list[str]) -> None:
    subprocess.check_call([str(CLI), *args], cwd=ROOT)


def render_probe(out: Path, probe: Path, midi: int, hold: float) -> None:
    run_cli(["elite-note", str(probe), str(midi), str(hold), str(out)])


def render_preset(out: Path, index: int, midi: int = 40, hold: float = 2.0) -> None:
    import tempfile

    bank = json.loads((ROOT / "assets" / "factory" / "preset_bank.json").read_text())
    with tempfile.NamedTemporaryFile(
        mode="w", suffix=".json", delete=False, encoding="utf-8"
    ) as tmp:
        tmp.write(json.dumps(bank["presets"][index]))
        tmp_path = Path(tmp.name)
    try:
        render_probe(out, tmp_path, midi, hold)
    finally:
        tmp_path.unlink(missing_ok=True)


def analyze(path: Path) -> dict:
    path = path.resolve()
    x, sr = read_mono_wav(path)
    assert sr == SR
    seg = sustain_segment(x)
    return {
        "path": str(path.relative_to(ROOT)),
        "peak_dbfs": peak_dbfs(x),
        "click_onset_db": click_onset_db(x, sr),
        "highband_mean_db_sustain": highband_mean_db(seg, sr),
        "sustain_window_sec": [SUSTAIN_FRAC[0] * len(x) / sr, SUSTAIN_FRAC[1] * len(x) / sr],
    }


def plot_sustain_spectrum(before: Path, after: Path, title: str, png: Path) -> None:
    xb, sr = read_mono_wav(before)
    xa, _ = read_mono_wav(after)
    sb, mb = spectrum_db(sustain_segment(xb), sr)
    sa, ma = spectrum_db(sustain_segment(xa), sr)
    plt.figure(figsize=(10, 4))
    plt.semilogx(sb[1:], mb[1:], label="before (#174)", alpha=0.9)
    plt.semilogx(sa[1:], ma[1:], label="after (PR fix)", alpha=0.9)
    ymax = max(float(np.max(mb[sb >= 40])), float(np.max(ma[sa >= 40]))) + 3.0
    plt.xlim(40, 20000)
    plt.ylim(ymax - 70.0, ymax)
    plt.xlabel("Hz")
    plt.ylabel("Magnitude (dB, unnormalized sustain segment)")
    plt.title(title)
    plt.legend()
    plt.grid(True, which="both", alpha=0.25)
    png.parent.mkdir(parents=True, exist_ok=True)
    plt.tight_layout()
    plt.savefig(png, dpi=140)
    plt.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out-dir", type=Path, default=ROOT / "docs" / "elite-pass" / "sendback")
    parser.add_argument("--plot", action="store_true")
    args = parser.parse_args()
    out = args.out_dir
    before = out / "before"
    after = out / "after"
    before.mkdir(parents=True, exist_ok=True)
    after.mkdir(parents=True, exist_ok=True)

    probe = ROOT / "docs" / "elite-pass" / "probes" / "phonk_dist_808.json"
    preset_idx = 214

    pairs = [
        ("phonk_dist_808.wav", lambda d: render_probe(d, probe, 40, 2.0)),
        ("preset_bass_808_chrome.wav", lambda d: render_preset(d, preset_idx, 40, 2.0)),
    ]

    report: dict = {"sustain_frac": list(SUSTAIN_FRAC), "highband_hz_min": HIGHBAND_HZ, "pairs": []}
    for name, _ in pairs:
        bb = before / name
        aa = after / name
        if not bb.is_file():
            print(f"WARN: missing before WAV {bb}", file=sys.stderr)
        if not aa.is_file():
            print(f"WARN: missing after WAV {aa}", file=sys.stderr)
        if bb.is_file() and aa.is_file():
            b = analyze(bb)
            a = analyze(aa)
            entry = {
                "name": name,
                "before": b,
                "after": a,
                "highband_delta_db": a["highband_mean_db_sustain"] - b["highband_mean_db_sustain"],
                "click_delta_db": a["click_onset_db"] - b["click_onset_db"],
            }
            report["pairs"].append(entry)
            if args.plot and name == "phonk_dist_808.wav":
                plot_sustain_spectrum(
                    bb,
                    aa,
                    "Phonk dist 808 — sustain spectrum (unnormalized, 35–55% of note)",
                    out / "plots" / "phonk_dist_808_sustain_spectrum.png",
                )

    (out / "metrics.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())