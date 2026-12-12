#!/usr/bin/env python3
"""Elite sound-pass metrics for Trap Lord Synth (offline measurements only)."""

from __future__ import annotations

import argparse
import json
import math
import subprocess
import sys
from dataclasses import asdict, dataclass
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build" / "TrapLordSynthRenderCLI_artefacts" / "Release" / "TrapLordSynthRenderCLI"
PROBE_DIR = ROOT / "docs" / "elite-pass" / "probes"
SR = 44100
CEILING_DBFS = -0.5

SCENARIOS: list[tuple[str, str, int, float]] = [
    ("alias_supersaw", "alias_supersaw.json", 96, 2.5),
    ("alias_wavetable", "alias_wavetable.json", 90, 2.5),
    ("phonk_dist_808", "phonk_dist_808.json", 40, 2.0),
]


@dataclass
class ScenarioMetrics:
    name: str
    midi_note: int
    fund_hz: float
    alias_residual_db: float
    alias_above_nyq_db: float
    click_onset_db: float
    peak_dbfs: float


def read_mono_wav(path: Path) -> tuple[np.ndarray, int]:
    import wave

    with wave.open(str(path), "rb") as wf:
        ch = wf.getnchannels()
        sw = wf.getsampwidth()
        sr = wf.getframerate()
        n = wf.getnframes()
        raw = wf.readframes(n)
    if sw == 3:
        data = np.frombuffer(raw, dtype=np.uint8).reshape(-1, sw * ch)
        ints = (
            data[:, 0].astype(np.int32)
            | (data[:, 1].astype(np.int32) << 8)
            | (data[:, 2].astype(np.int32) << 16)
        )
        ints = np.where(ints >= 1 << 23, ints - (1 << 24), ints)
        x = ints.astype(np.float64) / float(1 << 23)
    elif sw == 2:
        ints = np.frombuffer(raw, dtype=np.int16)
        x = ints.astype(np.float64) / 32768.0
    else:
        x = np.frombuffer(raw, dtype=np.float32).astype(np.float64)
    if ch > 1:
        x = x.reshape(-1, ch)[:, 0]
    return x, sr


def spectrum_db(x: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << int(math.ceil(math.log2(max(4096, len(x)))))
    win = np.hanning(min(len(x), n))[: len(x)]
    spec = np.fft.rfft(x * win, n=n)
    mag = np.abs(spec) + 1e-18
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    return freqs, 20.0 * np.log10(mag)


def alias_residual_db(x: np.ndarray, sr: int, f0: float) -> tuple[float, float]:
    """Inharmonic residual vs total (steady-state segment)."""
    start = int(0.35 * len(x))
    seg = x[start:]
    freqs, mag_db = spectrum_db(seg, sr)
    power = 10.0 ** (mag_db / 10.0)
    total = float(np.sum(power))
    if total <= 0:
        return 99.0, 99.0

    harmonic_mask = np.zeros_like(freqs, dtype=bool)
    nyq = sr * 0.5
    for k in range(1, 80):
        fk = k * f0
        if fk >= nyq:
            break
        harmonic_mask |= np.abs(freqs - fk) < max(18.0, fk * 0.025)

    residual = float(np.sum(power[~harmonic_mask]))
    above_nyq_fold = float(np.sum(power[freqs > 0.82 * nyq]))
    return 10.0 * math.log10(residual / total + 1e-18), 10.0 * math.log10(
        above_nyq_fold / total + 1e-18
    )


def click_onset_db(x: np.ndarray, sr: int) -> float:
    n = min(len(x) - 1, int(0.02 * sr))
    if n < 4:
        return -120.0
    d = np.diff(x[: n + 1])
    peak = float(np.max(np.abs(d)))
    return 20.0 * math.log10(peak + 1e-12)


def peak_dbfs(x: np.ndarray) -> float:
    return 20.0 * math.log10(float(np.max(np.abs(x))) + 1e-12)


def run_cli(args: list[str]) -> None:
    if not CLI.is_file():
        raise FileNotFoundError(f"Build TrapLordSynthRenderCLI first: {CLI}")
    subprocess.check_call([str(CLI), *args], cwd=ROOT)


def render_scenario(name: str, probe_json: str, midi: int, hold: float, out_wav: Path) -> None:
    run_cli(
        [
            "elite-note",
            str(PROBE_DIR / probe_json),
            str(midi),
            str(hold),
            str(out_wav),
        ]
    )


def measure_wav(path: Path, name: str, midi: int) -> ScenarioMetrics:
    x, sr = read_mono_wav(path)
    assert sr == SR, f"expected {SR} Hz got {sr}"
    f0 = 440.0 * (2.0 ** ((midi - 69) / 12.0))
    res, above = alias_residual_db(x, sr, f0)
    return ScenarioMetrics(
        name=name,
        midi_note=midi,
        fund_hz=f0,
        alias_residual_db=res,
        alias_above_nyq_db=above,
        click_onset_db=click_onset_db(x, sr),
        peak_dbfs=peak_dbfs(x),
    )


def run_cpu_benchmark() -> float:
    out = subprocess.check_output([str(CLI), "cpu-benchmark", "4000"], cwd=ROOT, text=True)
    for line in out.splitlines():
        if line.startswith("cpu_ms_per_block="):
            return float(line.split("=", 1)[1])
    raise RuntimeError("cpu_ms_per_block missing from cpu-benchmark output")


def plot_spectrum(before: Path, after: Path, title: str, png: Path) -> None:
    xb, sr = read_mono_wav(before)
    xa, _ = read_mono_wav(after)
    start = int(0.35 * len(xb))
    fb, mb = spectrum_db(xb[start:], sr)
    fa, ma = spectrum_db(xa[start:], sr)
    plt.figure(figsize=(10, 4))
    plt.semilogx(fb[1:], mb[1:], label="before", alpha=0.85)
    plt.semilogx(fa[1:], ma[1:], label="after", alpha=0.85)
    plt.xlim(40, 20000)
    plt.ylim(-90, 10)
    plt.xlabel("Hz")
    plt.ylabel("Magnitude (dB)")
    plt.title(title)
    plt.legend()
    plt.grid(True, which="both", alpha=0.25)
    png.parent.mkdir(parents=True, exist_ok=True)
    plt.tight_layout()
    plt.savefig(png, dpi=140)
    plt.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--tag", required=True, help="baseline | after")
    parser.add_argument("--out-dir", type=Path, default=ROOT / "docs" / "elite-pass")
    parser.add_argument(
        "--plot-against",
        type=Path,
        help="If set (after pass), overlay spectra vs this baseline WAV directory",
    )
    args = parser.parse_args()
    tag: str = args.tag
    out_dir: Path = args.out_dir
    wav_dir = out_dir / "wav" / tag
    wav_dir.mkdir(parents=True, exist_ok=True)

    scenario_metrics: list[ScenarioMetrics] = []
    for name, probe, midi, hold in SCENARIOS:
        wav = wav_dir / f"{name}.wav"
        render_scenario(name, probe, midi, hold, wav)
        scenario_metrics.append(measure_wav(wav, name, midi))

    cpu_ms = run_cpu_benchmark()

    summary = {
        "tag": tag,
        "cpu_ms_per_block_16voice": cpu_ms,
        "cpu_note": "Wall-clock mean ms for 4000×512-sample RT processBlock calls @ 44.1 kHz, 16-note chord held.",
        "scenarios": [asdict(m) for m in scenario_metrics],
        "mean_alias_residual_db": float(np.mean([m.alias_residual_db for m in scenario_metrics])),
    }
    metrics_path = out_dir / f"metrics_{tag}.json"
    metrics_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, indent=2))

    if args.plot_against is not None:
        plot_dir = out_dir / "plots"
        for name, _, _, _ in SCENARIOS:
            plot_spectrum(
                args.plot_against / f"{name}.wav",
                wav_dir / f"{name}.wav",
                f"Trap Lord elite pass — {name}",
                plot_dir / f"{name}_spectrum.png",
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())