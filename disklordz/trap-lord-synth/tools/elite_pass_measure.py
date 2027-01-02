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
BANK = ROOT / "assets" / "factory" / "preset_bank.json"
SR = 44100
CEILING_DBFS = -0.5

# (wav_stem, probe_json, midi, hold_seconds)
ALIAS_SCENARIOS: list[tuple[str, str, int, float]] = [
    ("alias_supersaw", "alias_supersaw.json", 96, 2.5),
    ("alias_wavetable", "alias_wavetable.json", 90, 2.5),
    ("phonk_dist_808", "phonk_dist_808.json", 40, 2.0),
]

EXTRA_SCENARIOS: list[tuple[str, str, int, float]] = [
    ("filter_ladder", "filter_ladder.json", 72, 2.0),
    ("envelope_pluck", "envelope_pluck.json", 64, 1.2),
    ("drift_unison", "drift_unison.json", 55, 2.5),
]

AREA_TARGETS = {
    "oscillator_aliasing": {"metric": "mean_alias_residual_db", "goal": -32.0, "higher_is_better": False},
    "envelope_voice_clicks": {"metric": "worst_click_onset_db", "goal": -28.0, "higher_is_better": False},
    "filter_stability": {"metric": "filter_runaway_peak_dbfs", "goal": -8.0, "higher_is_better": False},
    "analog_drift_character": {"metric": "drift_sideband_db", "goal": -42.0, "higher_is_better": False},
    "parameter_smoothing": {"metric": "cutoff_zipper_db", "goal": -50.0, "higher_is_better": False},
    "cpu": {"metric": "cpu_ms_per_block_16voice", "goal": 4.5, "higher_is_better": False},
    "preset_bank_depth": {"metric": "trap_phonk_depth_score", "goal": 85.0, "higher_is_better": True},
}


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
    else:
        x = np.frombuffer(raw, dtype=np.float32).astype(np.float64)
    if ch > 1 and sw != 3:
        x = x.reshape(-1, ch)[:, 0]
    return x, sr


def spectrum_db(x: np.ndarray, sr: int) -> tuple[np.ndarray, np.ndarray]:
    n = 1 << int(math.ceil(math.log2(max(4096, len(x)))))
    win = np.hanning(min(len(x), n))[: len(x)]
    spec = np.fft.rfft(x * win, n=n)
    mag = np.abs(spec) + 1e-18
    freqs = np.fft.rfftfreq(n, 1.0 / sr)
    return freqs, 20.0 * np.log10(mag)


def harmonic_mask(freqs: np.ndarray, f0: float, sr: int) -> np.ndarray:
    mask = np.zeros_like(freqs, dtype=bool)
    nyq = sr * 0.5
    for k in range(1, 80):
        fk = k * f0
        if fk >= nyq:
            break
        mask |= np.abs(freqs - fk) < max(18.0, fk * 0.025)
    return mask


def fund_peak_db(freqs: np.ndarray, mag_db: np.ndarray, f0: float) -> float:
    win = (freqs >= f0 * 0.92) & (freqs <= f0 * 1.08)
    if not np.any(win):
        return float(np.max(mag_db))
    return float(np.max(mag_db[win]))


def residual_spectrum_db(
    freqs: np.ndarray, mag_db: np.ndarray, f0: float, sr: int
) -> np.ndarray:
    """Power outside harmonic bins, expressed in dB relative to fundamental peak."""
    ref = fund_peak_db(freqs, mag_db, f0)
    power = 10.0 ** (mag_db / 10.0)
    hmask = harmonic_mask(freqs, f0, sr)
    residual = np.where(hmask, 1e-18, power)
    return 10.0 * np.log10(residual + 1e-18) - ref


def alias_residual_db(x: np.ndarray, sr: int, f0: float) -> tuple[float, float]:
    start = int(0.35 * len(x))
    seg = x[start:]
    freqs, mag_db = spectrum_db(seg, sr)
    power = 10.0 ** (mag_db / 10.0)
    total = float(np.sum(power))
    if total <= 0:
        return 99.0, 99.0

    hmask = harmonic_mask(freqs, f0, sr)
    nyq = sr * 0.5
    residual = float(np.sum(power[~hmask]))
    above_nyq_fold = float(np.sum(power[freqs > 0.82 * nyq]))
    return 10.0 * math.log10(residual / total + 1e-18), 10.0 * math.log10(
        above_nyq_fold / total + 1e-18
    )


def click_onset_db(x: np.ndarray, sr: int) -> float:
    """Max |diff| in the first ~4 ms after the signal leaves silence (voice-onset click)."""
    thresh = 10.0 ** (-55.0 / 20.0)
    above = np.flatnonzero(np.abs(x) > thresh)
    if above.size == 0:
        return -120.0
    start = int(above[0])
    end = min(len(x) - 1, start + int(0.004 * sr))
    if end <= start + 1:
        return -120.0
    d = np.diff(x[start : end + 1])
    peak = float(np.max(np.abs(d)))
    return 20.0 * math.log10(peak + 1e-12)


def peak_dbfs(x: np.ndarray) -> float:
    return 20.0 * math.log10(float(np.max(np.abs(x))) + 1e-12)


def steady_peak_dbfs(x: np.ndarray) -> float:
    start = int(0.45 * len(x))
    seg = x[start:]
    return peak_dbfs(seg)


def drift_sideband_db(x: np.ndarray, sr: int, f0: float) -> float:
    start = int(0.35 * len(x))
    seg = x[start:]
    freqs, mag_db = spectrum_db(seg, sr)
    power = 10.0 ** (mag_db / 10.0)
    total = float(np.sum(power))
    if total <= 0:
        return 0.0
    # Energy outside +/-35 Hz of first 6 harmonics (drift sidebands).
    harmonic_mask = np.zeros_like(freqs, dtype=bool)
    for k in range(1, 7):
        fk = k * f0
        harmonic_mask |= np.abs(freqs - fk) < 35.0
    side = float(np.sum(power[~harmonic_mask]))
    return 10.0 * math.log10(side / total + 1e-18)


def cutoff_zipper_db(x: np.ndarray, sr: int) -> float:
    """HF energy from block-rate cutoff steps (second difference proxy)."""
    n = min(len(x), int(1.2 * sr))
    if n < 64:
        return -99.0
    d2 = np.diff(x[:n], n=2)
    rms = float(np.sqrt(np.mean(d2 * d2)))
    return 20.0 * math.log10(rms + 1e-12)


def preset_trap_phonk_depth_score() -> float:
    bank = json.loads(BANK.read_text(encoding="utf-8"))
    presets = bank.get("presets", [])
    bass = [p for p in presets if p.get("category") == "Bass"]
    eng808 = sum(1 for p in bass if int(p.get("engine", -1)) in (4, 22))
    substyles = len({p.get("subStyle", "") for p in bass if p.get("subStyle")})
    trap_names = sum(
        1
        for p in presets
        if any(
            t in p.get("name", "").lower()
            for t in ("trap", "phonk", "808", "dungeon", "memphis", "underground")
        )
    )
    hits = sum(1 for p in presets if p.get("category") == "Hits/FX")
    score = 0.0
    score += min(35.0, eng808 * 2.5)
    score += min(25.0, substyles * 5.0)
    score += min(25.0, trap_names * 0.9)
    score += min(15.0, hits * 0.45)
    return float(min(100.0, score))


def area_defect(value: float, goal: float, higher_is_better: bool) -> float:
    if higher_is_better:
        return max(0.0, goal - value)
    return max(0.0, value - goal)


def run_cli(args: list[str]) -> None:
    if not CLI.is_file():
        raise FileNotFoundError(f"Build TrapLordSynthRenderCLI first: {CLI}")
    subprocess.check_call([str(CLI), *args], cwd=ROOT)


def render_scenario(
    name: str, probe_json: str, midi: int, hold: float, out_wav: Path, sample_rate: int = SR
) -> None:
    args = [
        "elite-note",
        str(PROBE_DIR / probe_json),
        str(midi),
        str(hold),
        str(out_wav),
    ]
    if sample_rate != SR:
        args.append(str(sample_rate))
    run_cli(args)


def render_cutoff_ramp(out_wav: Path, sample_rate: int = SR) -> None:
    run_cli(
        [
            "elite-cutoff-ramp",
            str(PROBE_DIR / "cutoff_sweep.json"),
            "60",
            "2.2",
            "250",
            "12000",
            str(out_wav),
            str(sample_rate),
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


def plot_alias_scenario(
    before: Path,
    after: Path,
    f0: float,
    title: str,
    png: Path,
    alias_before: float,
    alias_after: float,
) -> None:
    """Fund-normalized spectrum + harmonic-masked residual (gate metric) + delta readout."""
    xb, sr = read_mono_wav(before)
    xa, _ = read_mono_wav(after)
    start = int(0.35 * len(xb))
    fb, mb = spectrum_db(xb[start:], sr)
    fa, ma = spectrum_db(xa[start:], sr)
    ref_b = fund_peak_db(fb, mb, f0)
    ref_a = fund_peak_db(fa, ma, f0)
    nb = mb - ref_b
    na = ma - ref_a
    rb = residual_spectrum_db(fb, mb, f0, sr)
    ra = residual_spectrum_db(fa, ma, f0, sr)
    alias_delta = alias_after - alias_before

    fig, axes = plt.subplots(3, 1, figsize=(10, 9), gridspec_kw={"height_ratios": [2, 2, 1]})
    ax0, ax1, ax2 = axes

    ax0.semilogx(fb[1:], nb[1:], label="before", alpha=0.88, linewidth=1.1)
    ax0.semilogx(fa[1:], na[1:], label="after", alpha=0.88, linewidth=1.1)
    ax0.set_xlim(40, 20000)
    ax0.set_ylim(-72, 6)
    ax0.set_ylabel("dB rel. fundamental")
    ax0.set_title(title + " — harmonic spectrum")
    ax0.legend(loc="upper right")
    ax0.grid(True, which="both", alpha=0.25)

    ax1.semilogx(fb[1:], rb[1:], label=f"before residual ({alias_before:.2f} dB)", alpha=0.88)
    ax1.semilogx(fa[1:], ra[1:], label=f"after residual ({alias_after:.2f} dB)", alpha=0.88)
    ax1.set_ylim(-72, -8)
    ax1.set_ylabel("dB rel. fundamental")
    ax1.set_title("Non-harmonic residual (harmonic-masked, matches gate)")
    ax1.set_xlabel("Hz")
    ax1.legend(loc="upper right")
    ax1.grid(True, which="both", alpha=0.25)

    ax2.axhline(-32.0, color="0.35", linestyle="--", linewidth=1.2, label="goal −32 dB")
    ax2.bar(
        [0.0, 1.0],
        [alias_before, alias_after],
        width=0.55,
        color=["#c44e52", "#55a868"],
        tick_label=["before", "after"],
    )
    ax2.set_ylabel("alias_residual_db (lower is better)")
    ax2.set_title(f"Gate metric — Δ {alias_delta:+.2f} dB mean-probe contribution")
    ax2.grid(True, axis="y", alpha=0.25)
    ax2.legend(loc="upper right")
    ax2.set_xlim(-0.6, 1.6)

    fig.tight_layout()
    png.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(png, dpi=150)
    plt.close(fig)


def plot_spectrum(before: Path, after: Path, title: str, png: Path) -> None:
    """Legacy single-panel plot (non-alias extras)."""
    xb, sr = read_mono_wav(before)
    xa, _ = read_mono_wav(after)
    start = int(0.35 * len(xb))
    fb, mb = spectrum_db(xb[start:], sr)
    fa, ma = spectrum_db(xa[start:], sr)
    f0 = 440.0 * (2.0 ** ((60 - 69) / 12.0))
    ref_b = fund_peak_db(fb, mb, f0)
    ref_a = fund_peak_db(fa, ma, f0)
    plt.figure(figsize=(10, 4))
    plt.semilogx(fb[1:], mb[1:] - ref_b, label="before", alpha=0.85)
    plt.semilogx(fa[1:], ma[1:] - ref_a, label="after", alpha=0.85)
    plt.xlim(40, 20000)
    plt.ylim(-72, 6)
    plt.xlabel("Hz")
    plt.ylabel("dB rel. fundamental")
    plt.title(title)
    plt.legend()
    plt.grid(True, which="both", alpha=0.25)
    png.parent.mkdir(parents=True, exist_ok=True)
    plt.tight_layout()
    plt.savefig(png, dpi=140)
    plt.close()


def plot_area_focus(
    before: Path,
    after: Path,
    title: str,
    png: Path,
    y_focus: tuple[float, float] | None = None,
) -> None:
    plot_spectrum(before, after, title, png)
    if y_focus is None:
        return
    img = plt.imread(png)
    plt.close()
    xb, sr = read_mono_wav(before)
    xa, _ = read_mono_wav(after)
    start = int(0.35 * len(xb))
    fb, mb = spectrum_db(xb[start:], sr)
    fa, ma = spectrum_db(xa[start:], sr)
    plt.figure(figsize=(10, 4))
    plt.semilogx(fb[1:], mb[1:], label="before", alpha=0.9)
    plt.semilogx(fa[1:], ma[1:], label="after", alpha=0.9)
    plt.xlim(40, 20000)
    plt.ylim(y_focus[0], y_focus[1])
    plt.xlabel("Hz")
    plt.ylabel("Magnitude (dB)")
    plt.title(title + " (detail)")
    plt.legend()
    plt.grid(True, which="both", alpha=0.25)
    plt.tight_layout()
    detail = png.with_name(png.stem + "_detail" + png.suffix)
    plt.savefig(detail, dpi=140)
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
    for name, probe, midi, hold in ALIAS_SCENARIOS + EXTRA_SCENARIOS:
        wav = wav_dir / f"{name}.wav"
        render_scenario(name, probe, midi, hold, wav)
        scenario_metrics.append(measure_wav(wav, name, midi))

    ramp_wav = wav_dir / "cutoff_sweep_ramp.wav"
    render_cutoff_ramp(ramp_wav)
    ramp_x, _ = read_mono_wav(ramp_wav)

    cpu_ms = run_cpu_benchmark()
    depth_score = preset_trap_phonk_depth_score()

    by_name = {m.name: m for m in scenario_metrics}
    alias_probe_names = {a[0] for a in ALIAS_SCENARIOS}
    mean_alias = float(
        np.mean([m.alias_residual_db for m in scenario_metrics if m.name in alias_probe_names])
    )
    lead_only = ("alias_supersaw", "alias_wavetable")
    mean_alias_lead = float(
        np.mean([m.alias_residual_db for m in scenario_metrics if m.name in lead_only])
    )
    worst_click = float(max(m.click_onset_db for m in scenario_metrics))
    filter_runaway = steady_peak_dbfs(read_mono_wav(wav_dir / "filter_ladder.wav")[0])
    drift_db = drift_sideband_db(
        read_mono_wav(wav_dir / "drift_unison.wav")[0],
        SR,
        440.0 * (2.0 ** ((55 - 69) / 12.0)),
    )
    zipper_db = cutoff_zipper_db(ramp_x, SR)

    area_values = {
        "mean_alias_residual_db": mean_alias,
        "worst_click_onset_db": worst_click,
        "filter_runaway_peak_dbfs": filter_runaway,
        "drift_sideband_db": drift_db,
        "cutoff_zipper_db": zipper_db,
        "cpu_ms_per_block_16voice": cpu_ms,
        "trap_phonk_depth_score": depth_score,
    }

    areas: dict[str, dict] = {}
    worst_name = ""
    worst_defect = -1.0
    for area, spec in AREA_TARGETS.items():
        metric_key = spec["metric"]
        val = float(area_values[metric_key])
        defect = area_defect(val, spec["goal"], spec["higher_is_better"])
        areas[area] = {
            "metric": metric_key,
            "value": val,
            "goal": spec["goal"],
            "defect_db_or_units": defect,
            "higher_is_better": spec["higher_is_better"],
        }
        if defect > worst_defect:
            worst_defect = defect
            worst_name = area

    summary = {
        "tag": tag,
        "cpu_ms_per_block_16voice": cpu_ms,
        "cpu_note": "Wall-clock mean ms for 4000×512-sample RT processBlock calls @ 44.1 kHz, 16-note chord held.",
        "scenarios": [asdict(m) for m in scenario_metrics],
        "mean_alias_residual_db": mean_alias,
        "mean_alias_lead_probes_db": mean_alias_lead,
        "mean_alias_note": "Lead probes exclude phonk_dist_808 where macro-dirt counts as wideband residual.",
        "area_values": area_values,
        "areas": areas,
        "weakest_area": worst_name,
        "weakest_defect": worst_defect,
        "phonk_alias_residual_db": by_name["phonk_dist_808"].alias_residual_db,
    }
    metrics_path = out_dir / f"metrics_{tag}.json"
    metrics_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(summary, indent=2))

    if args.plot_against is not None:
        plot_dir = out_dir / "plots"
        baseline_metrics = {}
        base_json = out_dir / "metrics_baseline.json"
        if base_json.is_file():
            baseline_metrics = {
                s["name"]: s
                for s in json.loads(base_json.read_text(encoding="utf-8")).get("scenarios", [])
            }
        for name, _, midi, _ in ALIAS_SCENARIOS:
            f0 = 440.0 * (2.0 ** ((midi - 69) / 12.0))
            ab = float(baseline_metrics[name]["alias_residual_db"])
            aa = float(by_name[name].alias_residual_db)
            plot_alias_scenario(
                args.plot_against / f"{name}.wav",
                wav_dir / f"{name}.wav",
                f0,
                f"Trap Lord elite pass — {name}",
                plot_dir / f"{name}_spectrum.png",
                ab,
                aa,
            )
        plot_spectrum(
            args.plot_against / "envelope_pluck.wav",
            wav_dir / "envelope_pluck.wav",
            "Trap Lord elite pass — envelope_pluck",
            plot_dir / "envelope_pluck_spectrum.png",
        )
        base_zip = args.plot_against / "cutoff_sweep_ramp.wav"
        if base_zip.is_file():
            bz = cutoff_zipper_db(read_mono_wav(base_zip)[0], SR)
            az = cutoff_zipper_db(read_mono_wav(ramp_wav)[0], SR)
            plot_spectrum(
                base_zip,
                ramp_wav,
                f"Trap Lord elite pass — cutoff sweep (zipper {bz:.1f} → {az:.1f} dB)",
                plot_dir / "cutoff_sweep_ramp_spectrum.png",
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())