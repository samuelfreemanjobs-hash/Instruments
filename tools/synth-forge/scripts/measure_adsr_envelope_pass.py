#!/usr/bin/env python3
"""Elite pass: continuous ADSR segments + host filter state — multi-SR envelope metrics."""

from __future__ import annotations

import argparse
import json
import math
import sys
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from synth_forge.audio_engine import write_evidence_wav  # noqa: E402
from synth_forge.models import SynthParameters  # noqa: E402
from synth_forge.preview_dsp import (  # noqa: E402
    _exp_env_segment,
    adsr_envelope,
    bandlimited_wave,
    map_filter_cutoff_hz,
    _biquad_lowpass,
    synthesize_preview,
    synthesize_preview_host_blocks,
)

SAMPLE_RATES = (44100, 48000, 96000)


def _legacy_env(n: int, rate: int, p: SynthParameters) -> np.ndarray:
    sl = max(0.0, min(1.0, p.amp_sustain))
    a = max(1, int(max(0.001, p.amp_attack * 0.45) * rate))
    d = max(1, int(max(0.001, p.amp_decay * 0.55) * rate))
    r = max(1, int(max(0.001, p.amp_release * 0.85) * rate))
    body = max(0, n - a - d - r)
    parts = [_exp_env_segment(a, 0.0, 1.0, max(p.amp_attack * 0.25, 0.002), rate)]
    if d > 0:
        parts.append(_exp_env_segment(d, 1.0, sl, max(p.amp_decay * 0.2, 0.004), rate))
    if body > 0:
        parts.append(np.full(body, sl, dtype=np.float32))
    parts.append(
        _exp_env_segment(r, sl if body else float(parts[-1][-1]), 0.0, max(p.amp_release * 0.35, 0.006), rate)
    )
    env = np.concatenate(parts)
    return env[:n]


def _render_with_env(p: SynthParameters, rate: int, env: np.ndarray) -> np.ndarray:
    n = len(env)
    t = np.arange(n, dtype=np.float64) / rate
    mix = bandlimited_wave(2.0 * math.pi * 440.0 * t, p.osc1_wave, 440.0, rate) * p.master_volume
    mix = mix * env
    mix = _biquad_lowpass(mix, rate, map_filter_cutoff_hz(p.filter_cutoff), 0.2)
    peak = float(np.max(np.abs(mix)))
    if peak > 0.84:
        mix = mix * (0.84 / peak)
    return mix.astype(np.float32)


def _probe_params() -> SynthParameters:
    return SynthParameters(
        category="fm_pluck",
        osc1_wave=0.92,
        master_volume=0.85,
        amp_attack=0.008,
        amp_decay=0.4,
        amp_sustain=0.08,
        amp_release=0.25,
        filter_cutoff=0.55,
        lfo_rate=0.0,
        lfo_depth=0.0,
    )


def _host_block_filter_error(rate: int) -> dict[str, float]:
    params = SynthParameters(
        category="phonk_reese",
        osc1_wave=0.7,
        master_volume=0.8,
        filter_cutoff=0.32,
        filter_resonance=0.62,
        lfo_rate=0.0,
        lfo_depth=0.0,
        amp_attack=0.04,
        amp_sustain=0.85,
    )
    events = [(64, 0.68), (300, 0.22)]
    kwargs = dict(
        duration=1.0,
        rate=rate,
        fundamental_hz=82.0,
        block_size=512,
        cutoff_events=events,
    )
    carried, _ = synthesize_preview_host_blocks(params, **kwargs, reset_filter_each_block=False)
    reset, _ = synthesize_preview_host_blocks(params, **kwargs, reset_filter_each_block=True)
    err = float(np.max(np.abs(carried - reset)))
    rms = float(np.sqrt(np.mean((carried - reset) ** 2)))
    return {
        "host_filter_state_error_max_before_reset": round(err, 5),
        "host_filter_state_error_rms_before_reset": round(rms, 6),
        "host_filter_state_error_max_after_carry_db": 20 * math.log10(err + 1e-12),
    }


def measure_rate(rate: int, p: SynthParameters, *, duration: float = 1.2) -> dict[str, float | int]:
    n = int(rate * duration)
    legacy = _legacy_env(n, rate, p)
    modern = adsr_envelope(n, rate, p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release)
    s_old = _render_with_env(p, rate, legacy)
    s_new = _render_with_env(p, rate, modern)
    attack_len = int(0.02 * rate)
    spike_old = float(np.max(np.abs(np.diff(s_old[:attack_len]))))
    spike_new = float(np.max(np.abs(np.diff(s_new[:attack_len]))))
    body_start = int(0.15 * rate)
    body_len = int(0.08 * rate)
    body_old = float(np.sqrt(np.mean(s_old[body_start : body_start + body_len] ** 2)) + 1e-12)
    body_new = float(np.sqrt(np.mean(s_new[body_start : body_start + body_len] ** 2)) + 1e-12)
    row = {
        "sample_rate": rate,
        "envelope_max_step_before": round(float(np.max(np.abs(np.diff(legacy)))), 4),
        "envelope_max_step_after": round(float(np.max(np.abs(np.diff(modern)))), 4),
        "attack_diff_spike_before": round(spike_old, 5),
        "attack_diff_spike_after": round(spike_new, 5),
        "attack_spike_reduction_db": round(20 * math.log10(spike_old / max(spike_new, 1e-12)), 2),
        "body_rms_delta_db": round(20 * math.log10(body_new / body_old), 2),
    }
    row.update(_host_block_filter_error(rate))
    return row


def _bench() -> dict[str, float]:
    p = _probe_params()
    t0 = time.perf_counter()
    it = 80
    for _ in range(it):
        synthesize_preview(p, 1.2, 44100, fundamental_hz=440.0)
    elapsed = time.perf_counter() - t0
    return {"ms_per_render": round(elapsed / it * 1000, 3), "renders_per_sec": round(it / elapsed, 1)}


def build_metrics(phase: str) -> dict[str, object]:
    p = _probe_params()
    rows = [measure_rate(sr, p) for sr in SAMPLE_RATES]
    return {
        "phase": phase,
        "weakness": "ADSR segment joins had discontinuous levels (attack→decay jumps); "
        "short preview buffers could collapse decay; host blocks restarted filter state.",
        "fix": "Continuous segment levels, proportional segment fit, host-block DF2T carry",
        "probe": "fm_pluck fast attack + phonk_reese 512-sample CC jumps @ 64/300",
        "sample_rates_hz": list(SAMPLE_RATES),
        "per_rate": rows,
        "cpu_fm_pluck_probe": _bench(),
    }


def _write_plots(out_dir: Path) -> list[str]:
    import matplotlib.pyplot as plt

    out_dir.mkdir(parents=True, exist_ok=True)
    p = _probe_params()
    sr = 44100
    n = int(0.06 * sr)
    legacy = _legacy_env(n, sr, p)
    modern = adsr_envelope(n, sr, p.amp_attack, p.amp_decay, p.amp_sustain, p.amp_release)
    t_ms = np.arange(n) / sr * 1000
    fig, ax = plt.subplots(figsize=(9, 4.2))
    ax.plot(t_ms, legacy, label="Before (hard attack→decay join)", color="#ea580c", linewidth=1.2)
    ax.plot(t_ms, modern, label="After (continuous ADSR)", color="#0284c7", linewidth=1.2, linestyle="--")
    ax.set_xlabel("Time (ms)")
    ax.set_ylabel("Envelope")
    ax.set_title("Trap pluck ADSR — note-on region")
    ax.grid(True, alpha=0.25)
    ax.legend(loc="upper right")
    path = out_dir / "adsr_envelope_onset.png"
    fig.tight_layout()
    fig.savefig(path, dpi=150)
    plt.close(fig)
    return [path.name]


def render_wavs(out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    p = _probe_params()
    write_evidence_wav(p, out_dir / "demo_fm_pluck_after.wav", duration=1.2, rate=44100)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--json-out", type=Path, required=True)
    parser.add_argument("--phase", default="after_adsr_envelope_elite")
    parser.add_argument("--plots-dir", type=Path, default=None)
    parser.add_argument("--wav-dir", type=Path, default=None)
    args = parser.parse_args()
    metrics = build_metrics(args.phase)
    args.json_out.parent.mkdir(parents=True, exist_ok=True)
    args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.plots_dir:
        metrics["plots"] = _write_plots(args.plots_dir)
        args.json_out.write_text(json.dumps(metrics, indent=2) + "\n", encoding="utf-8")
    if args.wav_dir:
        render_wavs(args.wav_dir)


if __name__ == "__main__":
    main()