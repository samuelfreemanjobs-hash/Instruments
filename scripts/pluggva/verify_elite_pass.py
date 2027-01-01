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

    metrics = json.loads(metrics_path.read_text())

    before = ELITE / "demo_before_drive_legacy_E5_mono.wav"
    after = ELITE / "demo_after_drive_oversampled_E5_mono.wav"
    b, sr = read_wav(before)
    a, sr2 = read_wav(after)
    assert sr == sr2

    f0 = 659.26
    pass173 = harmonic_alias_ratio_db(b, sr, f0)
    elite = harmonic_alias_ratio_db(a, sr, f0)
    metrics["harmonic_alias_ratio_db_pass173"] = pass173
    metrics["harmonic_alias_ratio_db_elite"] = elite
    metrics_path.write_text(json.dumps(metrics, indent=2) + "\n")

    mean_delta = float(metrics.get("drive_matrix_mean_delta_db", 0.0))
    median_delta = float(metrics.get("drive_matrix_median_delta_db", 0.0))
    filter_pass3 = float(
        metrics.get(
            "filter_self_osc_freq_error_pct_pass3",
            metrics.get("filter_self_osc_freq_error_pct_legacy", 100.0),
        )
    )
    filter_elite = float(metrics.get("filter_self_osc_freq_error_pct_elite", 100.0))
    pass3_delta = float(metrics.get("pass3_primary_improvement_delta_db", 0.0))
    pass4_delta = float(metrics.get("pass4_primary_improvement_delta_pct", 0.0))
    pass5_delta = float(metrics.get("pass5_primary_improvement_delta_db", 0.0))
    pass6_delta = float(metrics.get("pass6_primary_improvement_delta_db", 0.0))
    unison_pass4 = float(metrics.get("unison_hf_alias_ratio_db_pass4", 0.0))
    unison_elite = float(metrics.get("unison_hf_alias_ratio_db_elite", 0.0))
    pass5_cpu_ratio = float(
        metrics.get(
            "pass5_cpu_ratio_vs_pass4_osc_48k",
            metrics.get("pass5_cpu_ratio_vs_pass4_osc", 99.0),
        )
    )

    if median_delta < -0.25:
        print(f"FAIL drive matrix median delta {median_delta:.2f} dB", file=sys.stderr)
        return 1

    if pass3_delta < 2.0:
        print(
            f"FAIL pass3 primary delta {pass3_delta:.2f} dB (need >= 2.0)",
            file=sys.stderr,
        )
        return 1

    if pass4_delta < 1.0:
        print(
            f"FAIL pass4 resonance tracking delta {pass4_delta:.2f} pct points (need >= 1.0)",
            file=sys.stderr,
        )
        return 1

    osc_alias_pass4 = float(metrics.get("osc_only_alias_floor_db_pass4", 0.0))
    osc_alias_elite = float(metrics.get("osc_only_alias_floor_db_elite", osc_alias_pass4))
    if pass5_delta < 2.0 or osc_alias_elite < osc_alias_pass4 + 2.0:
        print(
            f"FAIL pass5 osc-only alias floor delta {pass5_delta:.2f} dB "
            f"(pass4={osc_alias_pass4:.2f} elite={osc_alias_elite:.2f}, need >= 2.0)",
            file=sys.stderr,
        )
        return 1

    nh_pass4 = float(metrics.get("osc_only_nonharmonic_hf_power_db_pass4", 0.0))
    nh_elite = float(metrics.get("osc_only_nonharmonic_hf_power_db_elite", nh_pass4))
    if nh_elite >= nh_pass4 - 2.0:
        print(
            f"FAIL osc-only NH-HF pass4={nh_pass4:.2f} elite={nh_elite:.2f} dBFS",
            file=sys.stderr,
        )
        return 1

    if pass5_cpu_ratio > 1.65:
        print(
            f"FAIL pass5 CPU ratio vs pass4 osc {pass5_cpu_ratio:.3f} (need <= 1.65)",
            file=sys.stderr,
        )
        return 1

    sq_floor_pass5 = float(metrics.get("square_osc_alias_floor_db_pass5", 0.0))
    sq_floor_elite = float(metrics.get("square_osc_alias_floor_db_elite", sq_floor_pass5))
    sq_floor_delta_48 = float(metrics.get("square_osc_alias_floor_delta_db_48k", 0.0))
    sq_floor_delta_96 = float(metrics.get("square_osc_alias_floor_delta_db_96k", 0.0))
    if pass6_delta < 2.0 or sq_floor_elite < sq_floor_pass5 + 2.0:
        print(
            f"FAIL pass6 square osc alias floor delta {pass6_delta:.2f} dB "
            f"(pass5={sq_floor_pass5:.2f} elite={sq_floor_elite:.2f}, need >= 2.0)",
            file=sys.stderr,
        )
        return 1

    if sq_floor_delta_48 < 2.0 or sq_floor_delta_96 < 2.0:
        print(
            f"FAIL pass6 square alias floor 48k/96k deltas "
            f"{sq_floor_delta_48:.2f}/{sq_floor_delta_96:.2f} dB (need >= 2.0 each)",
            file=sys.stderr,
        )
        return 1

    sq_nh_pass5 = float(metrics.get("square_nonharmonic_hf_power_db_pass5", 0.0))
    sq_nh_elite = float(metrics.get("square_nonharmonic_hf_power_db_elite", sq_nh_pass5))
    if sq_nh_elite >= sq_nh_pass5 - 2.0:
        print(
            f"FAIL square NH-HF pass5={sq_nh_pass5:.2f} elite={sq_nh_elite:.2f} dBFS",
            file=sys.stderr,
        )
        return 1

    pass6_cpu_ratio = float(
        metrics.get(
            "pass6_cpu_ratio_vs_pass5_square_48k",
            metrics.get("pass6_cpu_ratio_vs_pass5_square", 99.0),
        )
    )
    if pass6_cpu_ratio > 1.55:
        print(
            f"FAIL pass6 square CPU ratio vs pass5 {pass6_cpu_ratio:.3f} (need <= 1.55)",
            file=sys.stderr,
        )
        return 1

    if filter_elite > 10.0 or filter_elite > filter_pass3 - 0.35:
        print(
            f"FAIL filter self-osc error pass3={filter_pass3:.1f}% elite={filter_elite:.1f}%",
            file=sys.stderr,
        )
        return 1

    matrix_path = ELITE / "drive_matrix.json"
    if not matrix_path.exists():
        print("missing drive_matrix.json", file=sys.stderr)
        return 1

    heatmap = ELITE / "drive_matrix_delta_heatmap.png"
    if not heatmap.exists():
        print(f"missing {heatmap}", file=sys.stderr)
        return 1

    for wav in [
        before,
        after,
        ELITE / "demo_before_filterzip_pluck_C4_mono.wav",
        ELITE / "demo_after_filterzip_pluck_C4_mono.wav",
        ELITE / "demo_before_cutoff_step_zipper_mono.wav",
        ELITE / "demo_after_cutoff_step_zipper_mono.wav",
        ELITE / "demo_before_filter_selfosc_pass3_mono.wav",
        ELITE / "demo_after_filter_selfosc_tpt_mono.wav",
        ELITE / "demo_before_unison_lead_pass4_mono.wav",
        ELITE / "demo_after_unison_lead_pass5_os_mono.wav",
        ELITE / "demo_before_unison_square_pass5_mono.wav",
        ELITE / "demo_after_unison_square_pass6_bl_mono.wav",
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

    for png in [
        ELITE / "spectrum_drive_before_after.png",
        ELITE / "spectrum_filterzip_before_after.png",
        ELITE / "spectrum_cutoff_step_zipper_before_after.png",
        ELITE / "spectrum_filter_selfosc_before_after.png",
        ELITE / "spectrum_unison_lead_before_after.png",
        ELITE / "spectrum_unison_square_before_after.png",
    ]:
        if not png.exists():
            print(f"missing {png}", file=sys.stderr)
            return 1

    steal_delta = float(metrics.get("voice_steal_max_jump_delta_db", 0.0))
    hygiene_delta = float(metrics.get("note_on_hygiene_delta_db", 0.0))
    print(
        f"ok drive matrix mean {mean_delta:.2f} dB median {median_delta:.2f} dB; "
        f"filter self-osc {filter_pass3:.1f}% -> {filter_elite:.1f}% (pass4 +{pass4_delta:.1f} pct-pts); "
        f"unison NH-HF suppression {pass5_delta:.1f} dB (alias ratio {unison_pass4:.1f} -> {unison_elite:.1f}); "
        f"pass6 square alias floor +{pass6_delta:.1f} dB; "
        f"pass5 CPU ratio {pass5_cpu_ratio:.3f}; pass6 square CPU ratio {pass6_cpu_ratio:.3f}; "
        f"pass3 voice steal delta {steal_delta:.1f} dB, note-on hygiene delta {hygiene_delta:.1f} dB"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())