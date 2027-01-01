#!/usr/bin/env python3
"""Offline measurement suite for WAVE-909 elite sound-quality pass."""
from __future__ import annotations

import json
import math
import subprocess
import sys
import time
from dataclasses import dataclass, asdict
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

REPO = Path(__file__).resolve().parents[3]
RENDER = REPO / "build/Wave909/Wave909OfflineRender"
ROOT_OUT = Path(__file__).resolve().parent
OUT_DIR = ROOT_OUT
SR = 48000.0
BLOCK = 512
GATE_SCENARIO = "wt_high_darkbell_c7"
GATE_METRIC_KEY = "inharmonic_alias_peak_dbfs"


def midi_to_hz(n: int) -> float:
    return 440.0 * (2.0 ** ((n - 69) / 12.0))


def read_wav_mono(path: Path) -> tuple[np.ndarray, float]:
    import struct

    data = path.read_bytes()
    fmt_off = data.find(b"fmt ")
    if fmt_off < 0:
        raise RuntimeError(f"invalid wav: {path}")
    audio_format, ch, sr, _br, _align, bits = struct.unpack_from("<HHIIHH", data, fmt_off + 8)
    data_off = data.find(b"data")
    data_size = struct.unpack_from("<I", data, data_off + 4)[0]
    pcm = data[data_off + 8 : data_off + 8 + data_size]
    if bits == 24 and audio_format == 1:
        arr = np.frombuffer(pcm, dtype=np.uint8).reshape(-1, 3)
        v = (
            arr[:, 0].astype(np.int32)
            | (arr[:, 1].astype(np.int32) << 8)
            | (arr[:, 2].astype(np.int32) << 16)
        )
        v = np.where(v & (1 << 23), v - (1 << 24), v)
        x = v.astype(np.float64) / (2**23)
        if ch == 2:
            x = x.reshape(-1, 2).mean(axis=1)
    elif bits == 16 and audio_format == 1:
        ints = np.frombuffer(pcm, dtype=np.int16)
        x = ints.astype(np.float64) / 32768.0
        if ch == 2:
            x = x.reshape(-1, 2).mean(axis=1)
    else:
        raise RuntimeError(f"unsupported wav {path}: fmt={audio_format} bits={bits}")
    return x, float(sr)


def peak_dbfs(x: np.ndarray) -> float:
    p = float(np.max(np.abs(x)))
    if p < 1e-12:
        return -120.0
    return 20.0 * math.log10(p)


def steady_slice(x: np.ndarray, sr: float, skip_s: float = 0.08, dur_s: float = 0.4) -> np.ndarray:
    i0 = int(skip_s * sr)
    i1 = min(len(x), i0 + int(dur_s * sr))
    return x[i0:i1]


def spectrum_db(x: np.ndarray, sr: float) -> tuple[np.ndarray, np.ndarray]:
    w = np.hanning(len(x))
    X = np.fft.rfft(x * w)
    mag = np.abs(X) / (np.sum(w) + 1e-12)
    mag = np.maximum(mag, 1e-12)
    freqs = np.fft.rfftfreq(len(x), 1.0 / sr)
    return freqs, 20.0 * np.log10(mag)


def inharmonic_alias_peak_db(
    x: np.ndarray, sr: float, f0: float, max_harm: int = 32, cents_tol: float = 35.0
) -> float:
    seg = steady_slice(x, sr)
    freqs, db = spectrum_db(seg, sr)
    nyq = sr * 0.5
    f0 = max(f0, 20.0)
    harm_bins = []
    for h in range(1, max_harm + 1):
        hf = f0 * h
        if hf >= nyq * 0.98:
            break
        harm_bins.append(hf)
    alias_db = -120.0
    for i, f in enumerate(freqs):
        if f < 80.0 or f > nyq * 0.98:
            continue
        is_harm = False
        for hf in harm_bins:
            cents = 1200.0 * math.log2(f / hf) if hf > 0 else 9999.0
            if abs(cents) <= cents_tol:
                is_harm = True
                break
        if not is_harm:
            alias_db = max(alias_db, float(db[i]))
    return alias_db


def click_peak_db(
    x: np.ndarray,
    sr: float,
    window_ms: float = 3.0,
    center_s: float | None = None,
) -> float:
    n = int(window_ms * 0.001 * sr)
    if n < 4:
        return -120.0
    if center_s is not None:
        center = int(center_s * sr)
        half = n // 2
        i0 = max(0, center - half)
        i1 = min(len(x), i0 + n)
        head = x[i0:i1]
    else:
        head = x[:n]
    # High-pass-ish: sample-to-sample delta emphasis for clicks
    d = np.diff(head)
    p = float(np.max(np.abs(d)))
    if p < 1e-12:
        return -120.0
    return 20.0 * math.log10(p)


def hf_alias_band_dbfs(x: np.ndarray, sr: float, hf_start_hz: float = 12000.0) -> float:
    seg = steady_slice(x, sr)
    freqs, db = spectrum_db(seg, sr)
    mask = freqs >= hf_start_hz
    if not np.any(mask):
        return -120.0
    return float(np.max(db[mask]))


def thd_percent(x: np.ndarray, sr: float, f0: float, n_harm: int = 8) -> float:
    seg = steady_slice(x, sr)
    freqs, mag_lin = spectrum_db(seg, sr)
    mag_lin = 10.0 ** (mag_lin / 20.0)

    def bin_at(hz: float) -> int:
        return int(round(hz / (sr / (2 * (len(mag_lin) - 1)))))

    i0 = bin_at(f0)
    fund = float(mag_lin[min(max(i0, 0), len(mag_lin) - 1)])
    if fund < 1e-9:
        return 0.0
    harm_power = 0.0
    for h in range(2, n_harm + 1):
        hf = f0 * h
        if hf >= sr * 0.49:
            break
        ih = bin_at(hf)
        harm_power += float(mag_lin[min(max(ih, 0), len(mag_lin) - 1)]) ** 2
    return 100.0 * math.sqrt(harm_power) / fund


def render_wav(
    out: Path,
    program: int,
    note: int,
    velocity: int = 100,
    seconds: float = 1.0,
    sr: float = SR,
    mode: str | None = None,
) -> None:
    out.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(RENDER),
        str(out),
        str(program),
        str(note),
        str(velocity),
        str(seconds),
        str(int(sr)),
    ]
    if mode:
        cmd.append(mode)
    subprocess.run(cmd, check=True, capture_output=True, text=True)


def cpu_bench_seconds() -> float:
    exe = REPO / "build/Wave909/Wave909CpuBench"
    if not exe.is_file():
        return float("nan")
    r = subprocess.run([str(exe)], capture_output=True, text=True, check=True)
    lines = r.stdout.strip().splitlines()
    for line in lines:
        if line.startswith("cpu_pct_one_instance"):
            return float(line.split("=")[1])
    return float("nan")


def param_zipper_dbfs(sample_rate: float) -> float:
    exe = REPO / "build/Wave909/Wave909ParamZipperBench"
    if not exe.is_file():
        return float("nan")
    r = subprocess.run([str(exe), str(int(sample_rate))], capture_output=True, text=True, check=True)
    for line in r.stdout.splitlines():
        if line.startswith("param_zipper_max_step_dbfs="):
            return float(line.split("=")[1])
    return float("nan")


@dataclass
class Scenario:
    id: str
    program: int
    note: int
    seconds: float
    desc: str


SCENARIOS = [
    Scenario("wt_high_darkbell_c7", 3, 96, 1.0, "Bright wavetable high note (alias probe)"),
    Scenario("wt_high_metallic_c7", 6, 96, 1.0, "Destructive metallic high note"),
    Scenario("drive_phonk_cowbell", 4, 72, 1.0, "Phonk cowbell drive+circuit"),
    Scenario("subzero_808", 0, 36, 1.0, "Sub-Zero 808 destructive"),
    Scenario("pluck_click", 2, 60, 0.25, "Fast pluck onset click probe"),
    Scenario("darkbell_c5", 3, 72, 1.0, "Golden parity preset3"),
    Scenario("voice_steal_poly17", 0, 36, 0.5, "16-voice hold + 17th steal"),
]


def run_suite(tag: str, sample_rate: float = SR) -> dict:
    wav_dir = OUT_DIR / f"wav_{tag}"
    spec_dir = OUT_DIR / f"spectrum_{tag}"
    wav_dir.mkdir(parents=True, exist_ok=True)
    spec_dir.mkdir(parents=True, exist_ok=True)

    results: dict = {
        "sample_rate_hz": sample_rate,
        "block_size": BLOCK,
        "tag": tag,
        "scenarios": {},
        "cpu_pct_one_instance_16voice": cpu_bench_seconds() if sample_rate == SR else None,
        "param_zipper_max_step_dbfs": param_zipper_dbfs(sample_rate),
        "preset_count": 8,
    }

    for sc in SCENARIOS:
        wav_path = wav_dir / f"{sc.id}.wav"
        mode = "poly17hold" if sc.id == "voice_steal_poly17" else None
        render_wav(wav_path, sc.program, sc.note, seconds=sc.seconds, sr=sample_rate, mode=mode)
        x, sr = read_wav_mono(wav_path)
        # normalize peak to -0.5 dBFS for fair spectral compare
        pk = float(np.max(np.abs(x)))
        if pk > 1e-9:
            target = 10.0 ** (-0.5 / 20.0)
            x = x * (target / pk)

        f0 = midi_to_hz(sc.note)
        alias_db = inharmonic_alias_peak_db(x, sr, f0)
        hf_alias_db = hf_alias_band_dbfs(x, sr)
        thd = thd_percent(x, sr, f0)
        measure_click = sc.id in ("pluck_click", "voice_steal_poly17")
        if measure_click and sc.id == "voice_steal_poly17":
            click_db = click_peak_db(x, sr, window_ms=12.0, center_s=0.085)
        elif measure_click:
            click_db = click_peak_db(x, sr, window_ms=3.0)
        else:
            click_db = None
        pk_db = peak_dbfs(x)

        freqs, db = spectrum_db(steady_slice(x, sr), sr)
        fig, ax = plt.subplots(figsize=(8, 3), dpi=120)
        ax.plot(freqs, db, linewidth=0.8)
        ax.set_xlim(0, min(20000, sr * 0.5))
        ax.set_ylim(-120, max(-20, pk_db + 3))
        ax.set_xlabel("Hz")
        ax.set_ylabel("dBFS (rel)")
        ax.set_title(f"{sc.id} [{tag}]")
        ax.grid(True, alpha=0.3)
        spec_path = spec_dir / f"{sc.id}.png"
        fig.tight_layout()
        fig.savefig(spec_path)
        plt.close(fig)

        results["scenarios"][sc.id] = {
            "desc": sc.desc,
            "program": sc.program,
            "midi_note": sc.note,
            "f0_hz": f0,
            "peak_dbfs": pk_db,
            "inharmonic_alias_peak_dbfs": alias_db,
            "hf_alias_band_peak_dbfs": hf_alias_db,
            "thd_percent": thd,
            "click_delta_peak_dbfs": click_db,
            "wav": str(wav_path.relative_to(OUT_DIR)),
            "spectrum_png": str(spec_path.relative_to(OUT_DIR)),
        }

    return results


def normalize_peak_half_db(x: np.ndarray) -> np.ndarray:
    pk = float(np.max(np.abs(x)))
    if pk < 1e-9:
        return x
    target = 10.0 ** (-0.5 / 20.0)
    return x * (target / pk)


def write_gate_comparison_plots() -> None:
    """Before / after / delta (Δ dB) triptych for the gate scenario."""
    wav_b = OUT_DIR / "wav_before" / f"{GATE_SCENARIO}.wav"
    wav_a = OUT_DIR / "wav_after" / f"{GATE_SCENARIO}.wav"
    if not wav_b.is_file() or not wav_a.is_file():
        return

    xb, sr = read_wav_mono(wav_b)
    xa, sr = read_wav_mono(wav_a)
    xb = normalize_peak_half_db(xb)
    xa = normalize_peak_half_db(xa)

    seg_b = steady_slice(xb, sr)
    seg_a = steady_slice(xa, sr)
    n = min(len(seg_b), len(seg_a))
    seg_b = seg_b[:n]
    seg_a = seg_a[:n]

    freqs_b, db_b = spectrum_db(seg_b, sr)
    freqs_a, db_a = spectrum_db(seg_a, sr)
    delta = db_a - db_b
    y_lo = -90.0
    y_hi_b = float(np.percentile(db_b[freqs_b < 20000], 99.5)) + 4.0
    y_hi_a = float(np.percentile(db_a[freqs_a < 20000], 99.5)) + 4.0
    y_hi = max(y_hi_b, y_hi_a, -40.0)

    comp_dir = OUT_DIR / "spectrum_compare"
    comp_dir.mkdir(parents=True, exist_ok=True)
    art_dir = Path("/opt/cursor/artifacts/wave909-pass3")
    art_dir.mkdir(parents=True, exist_ok=True)

    for out_path in (comp_dir / f"{GATE_SCENARIO}_gate_metric.png", art_dir / f"{GATE_SCENARIO}_gate_metric.png"):
        fig, axes = plt.subplots(3, 1, figsize=(10, 7), dpi=120, sharex=True)
        axes[0].plot(freqs_b, db_b, color="#c44", linewidth=0.8)
        axes[0].set_ylabel("dBFS")
        axes[0].set_ylim(y_lo, y_hi)
        axes[0].set_title(f"{GATE_SCENARIO} — before (parent)")
        axes[0].grid(True, alpha=0.3)

        axes[1].plot(freqs_a, db_a, color="#2a8", linewidth=0.8)
        axes[1].set_ylabel("dBFS")
        axes[1].set_ylim(y_lo, y_hi)
        axes[1].set_title(f"{GATE_SCENARIO} — after (pass #3)")
        axes[1].grid(True, alpha=0.3)

        axes[2].plot(freqs_a, delta, color="#333", linewidth=0.8)
        axes[2].axhline(0.0, color="#999", linewidth=0.6)
        axes[2].set_xlim(0, min(20000, sr * 0.5))
        axes[2].set_ylim(-24, 24)
        axes[2].set_xlabel("Hz")
        axes[2].set_ylabel("Δ dB")
        axes[2].set_title(f"Δ spectrum (after − before) — gate: {GATE_METRIC_KEY}")
        axes[2].grid(True, alpha=0.3)

        fig.tight_layout()
        fig.savefig(out_path)
        plt.close(fig)


def write_pass_metrics(pass_num: int, before: dict, after: dict) -> None:
    deltas: dict = {}
    for sid, bsc in before.get("scenarios", {}).items():
        asc = after.get("scenarios", {}).get(sid, {})
        entry: dict = {}
        for key in ("inharmonic_alias_peak_dbfs", "hf_alias_band_peak_dbfs", "click_delta_peak_dbfs"):
            bv = bsc.get(key)
            av = asc.get(key)
            if bv is not None and av is not None:
                entry[f"{key}_delta_db"] = round(av - bv, 2)
        if entry:
            deltas[sid] = entry

    payload = {
        "plugin": "WAVE-909",
        "pass": pass_num,
        "measurement": {"sample_rate_hz": SR, "block_size": BLOCK},
        "gate": {"scenario": GATE_SCENARIO, "metric": GATE_METRIC_KEY},
        "before": {
            "cpu_pct_one_instance_16voice": before.get("cpu_pct_one_instance_16voice"),
            "scenarios": {k: {m: v.get(m) for m in (
                "inharmonic_alias_peak_dbfs",
                "hf_alias_band_peak_dbfs",
                "click_delta_peak_dbfs",
                "thd_percent",
            ) if v.get(m) is not None} for k, v in before.get("scenarios", {}).items()},
        },
        "after": {
            "cpu_pct_one_instance_16voice": after.get("cpu_pct_one_instance_16voice"),
            "scenarios": {k: {m: v.get(m) for m in (
                "inharmonic_alias_peak_dbfs",
                "hf_alias_band_peak_dbfs",
                "click_delta_peak_dbfs",
                "thd_percent",
            ) if v.get(m) is not None} for k, v in after.get("scenarios", {}).items()},
        },
        "deltas": deltas,
    }
    gate_b = before.get("scenarios", {}).get(GATE_SCENARIO, {}).get(GATE_METRIC_KEY)
    gate_a = after.get("scenarios", {}).get(GATE_SCENARIO, {}).get(GATE_METRIC_KEY)
    if gate_b is not None and gate_a is not None:
        payload["gate_metric_delta_db"] = round(gate_a - gate_b, 2)

    out = OUT_DIR / "metrics.json"
    out.write_text(json.dumps(payload, indent=2) + "\n")


def run_multi_rate_suite(tag: str) -> dict:
    merged: dict = {"tag": tag, "sample_rates_hz": [], "by_sample_rate": {}, "cpu_pct_one_instance_16voice": cpu_bench_seconds()}
    for sr in (44100.0, 48000.0, 96000.0):
        merged["sample_rates_hz"].append(sr)
        merged["by_sample_rate"][str(int(sr))] = run_suite(f"{tag}_{int(sr)}", sample_rate=sr)
    return merged


def write_pass4_metrics(before: dict, after: dict) -> None:
    payload = {
        "plugin": "WAVE-909",
        "pass": 4,
        "gate": {
            "scenario": "param_zipper_split_block",
            "metric": "param_zipper_max_step_dbfs",
            "description": "512-sample blocks; cutoff steps at samples 64 and 300 (Haunted Keys preset)",
        },
        "before": before,
        "after": after,
        "zipper_delta_dbfs": {},
    }
    for sr in before.get("by_sample_rate", {}):
        b = before["by_sample_rate"][sr].get("param_zipper_max_step_dbfs")
        a = after["by_sample_rate"][sr].get("param_zipper_max_step_dbfs")
        if b is not None and a is not None:
            payload["zipper_delta_dbfs"][sr] = round(a - b, 2)
    (OUT_DIR / "metrics.json").write_text(json.dumps(payload, indent=2) + "\n")


def main() -> int:
    global OUT_DIR
    if not RENDER.is_file():
        print(f"Missing {RENDER}; build Wave909OfflineRender first", file=sys.stderr)
        return 1
    args = sys.argv[1:]
    tag = "run"
    if args and args[0] in ("before", "after", "run"):
        tag = args.pop(0)
    pass_num = 0
    if args and args[0] == "--pass3":
        OUT_DIR = ROOT_OUT / "pass3"
        pass_num = 3
        args.pop(0)
    if args and args[0] == "--pass4":
        OUT_DIR = ROOT_OUT / "pass4"
        pass_num = 4
        args.pop(0)

    if pass_num == 4:
        data = run_multi_rate_suite(tag)
        out_json = OUT_DIR / f"metrics_{tag}.json"
        out_json.write_text(json.dumps(data, indent=2) + "\n")
        if tag == "after" and (OUT_DIR / "metrics_before.json").is_file():
            before = json.loads((OUT_DIR / "metrics_before.json").read_text())
            write_pass4_metrics(before, data)
        print(json.dumps(data, indent=2))
        return 0

    data = run_suite(tag)
    out_json = OUT_DIR / f"metrics_{tag}.json"
    out_json.write_text(json.dumps(data, indent=2) + "\n")
    if tag == "after" and (OUT_DIR / "metrics_before.json").is_file():
        before = json.loads((OUT_DIR / "metrics_before.json").read_text())
        write_gate_comparison_plots()
        write_pass_metrics(3, before, data)
    print(json.dumps(data, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())