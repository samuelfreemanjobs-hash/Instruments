#!/usr/bin/env python3
"""Contract tests for committed Plugg VA elite-pass artifacts."""

from __future__ import annotations

import json
import sys
import wave
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[2]
ELITE = REPO / "PluggVA" / "Docs" / "elite-pass"


def harmonic_alias_ratio_db(samples: np.ndarray, sr: int, f0: float) -> float:
    n = min(len(samples), 65536)
    seg = samples[-n:]
    mag = np.abs(np.fft.rfft(seg * np.hanning(n)))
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


def read_wav(path: Path) -> tuple[np.ndarray, int]:
    with wave.open(str(path), "rb") as wf:
        sr = wf.getframerate()
        raw = wf.readframes(wf.getnframes())
    return np.frombuffer(raw, dtype=np.int16).astype(np.float64) / 32768.0, sr


def main() -> int:
    metrics_path = ELITE / "measurements.json"
    if not metrics_path.exists():
        print("missing measurements.json", file=sys.stderr)
        return 1

    before = ELITE / "demo_before_drive_legacy_E5_mono.wav"
    after = ELITE / "demo_after_drive_oversampled_E5_mono.wav"
    b, sr = read_wav(before)
    a, sr2 = read_wav(after)
    assert sr == sr2

    f0 = 329.63
    legacy = harmonic_alias_ratio_db(b, sr, f0)
    improved = harmonic_alias_ratio_db(a, sr, f0)
    metrics = json.loads(metrics_path.read_text())
    metrics["harmonic_alias_ratio_db_legacy"] = legacy
    metrics["harmonic_alias_ratio_db_oversampled"] = improved
    metrics_path.write_text(json.dumps(metrics, indent=2) + "\n")

    if improved + 0.25 < legacy:
        print(f"FAIL harmonic/alias ratio {legacy:.2f} -> {improved:.2f} dB", file=sys.stderr)
        return 1

    for wav in [
        before,
        after,
        ELITE / "demo_before_filterzip_pluck_C4_mono.wav",
        ELITE / "demo_after_filterzip_pluck_C4_mono.wav",
    ]:
        if not wav.exists():
            print(f"missing {wav}", file=sys.stderr)
            return 1
        x, _ = read_wav(wav)
        peak = float(np.max(np.abs(x)))
        ceiling = 10 ** (-0.5 / 20)
        if peak > ceiling + 1e-4:
            print(f"FAIL peak {peak:.4f} > {ceiling:.4f} in {wav.name}", file=sys.stderr)
            return 1

    pngs = [
        ELITE / "spectrum_drive_before_after.png",
        ELITE / "spectrum_filterzip_before_after.png",
    ]
    for png in pngs:
        if not png.exists():
            print(f"missing {png}", file=sys.stderr)
            return 1

    print(f"ok harmonic/alias {legacy:.2f} -> {improved:.2f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())