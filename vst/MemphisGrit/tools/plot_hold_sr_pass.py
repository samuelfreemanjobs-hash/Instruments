#!/usr/bin/env python3
"""Sample-hold edge metrics across 44.1 / 48 / 96 kHz (540 Hz lo-fi + sweep)."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np

try:
    import matplotlib.pyplot as plt
except ImportError:
    plt = None

from plot_hold_declick_pass import click_proxy_automation, hold_edge_proxy, read_wav_mono


def main() -> int:
    p = argparse.ArgumentParser()
    for side in ("before", "after"):
        for sr in ("441", "48", "96"):
            p.add_argument(f"--{side}-tone-{sr}", type=Path, required=True)
            p.add_argument(f"--{side}-sweep-{sr}", type=Path, required=True)
    p.add_argument("--out-json", type=Path, required=True)
    p.add_argument("--out-png", type=Path, required=True)
    args = p.parse_args()

    def tone_pack(prefix: str) -> dict[str, dict]:
        out: dict[str, dict] = {}
        for key, suf in (("44100", "441"), ("48000", "48"), ("96000", "96")):
            path: Path = getattr(args, f"{prefix}_tone_{suf}")
            x, sample_rate = read_wav_mono(path)
            assert int(sample_rate) == int(key)
            out[key] = hold_edge_proxy(x, int(sample_rate))
        return out

    def sweep_pack(prefix: str) -> dict[str, dict]:
        out: dict[str, dict] = {}
        for key, suf in (("44100", "441"), ("48000", "48"), ("96000", "96")):
            path = getattr(args, f"{prefix}_sweep_{suf}")
            x, sample_rate = read_wav_mono(path)
            assert int(sample_rate) == int(key)
            out[key] = click_proxy_automation(x, int(sample_rate))
        return out

    before_tone = tone_pack("before")
    after_tone = tone_pack("after")
    before_sweep = sweep_pack("before")
    after_sweep = sweep_pack("after")

    sweep_imp = {
        k: before_sweep[k]["lofi_sweep_click_max_step_dbfs"]
        - after_sweep[k]["lofi_sweep_click_max_step_dbfs"]
        for k in before_sweep
    }
    air_imp = {
        k: before_tone[k]["hold_edge_air_deriv_rms_dbfs"] - after_tone[k]["hold_edge_air_deriv_rms_dbfs"]
        for k in before_tone
    }

    metrics = {
        "primary_metric": "lofi_sweep_click_max_step_dbfs improvement (dB; higher = less click/zipper)",
        "lofi_sweep_click_max_step_improvement_db": sweep_imp,
        "hold_edge_air_deriv_improvement_db": air_imp,
        "before_tone": before_tone,
        "after_tone": after_tone,
        "before_sweep": before_sweep,
        "after_sweep": after_sweep,
    }
    args.out_json.parent.mkdir(parents=True, exist_ok=True)
    args.out_json.write_text(json.dumps(metrics, indent=2) + "\n")
    print(json.dumps(metrics, indent=2))

    if plt is not None:
        fig, axes = plt.subplots(1, 2, figsize=(10, 4))
        keys = ["44100", "48000", "96000"]
        x = np.arange(3)
        w = 0.35
        b = [before_sweep[k]["lofi_sweep_click_max_step_dbfs"] for k in keys]
        a = [after_sweep[k]["lofi_sweep_click_max_step_dbfs"] for k in keys]
        axes[0].bar(x - w / 2, b, width=w, label="before", alpha=0.85)
        axes[0].bar(x + w / 2, a, width=w, label="after", alpha=0.85)
        axes[0].set_xticks(x, keys)
        axes[0].set_ylabel("dBFS")
        axes[0].set_title("Lo-fi sweep — max sample step (less negative = softer)")
        axes[0].legend()
        axes[0].grid(True, alpha=0.3)

        b2 = [before_tone[k]["hold_edge_air_deriv_rms_dbfs"] for k in keys]
        a2 = [after_tone[k]["hold_edge_air_deriv_rms_dbfs"] for k in keys]
        axes[1].bar(x - w / 2, b2, width=w, label="before", alpha=0.85)
        axes[1].bar(x + w / 2, a2, width=w, label="after", alpha=0.85)
        axes[1].set_xticks(x, keys)
        axes[1].set_ylabel("dBFS")
        axes[1].set_title("540 Hz lo-fi tone — 8–16 kHz deriv RMS")
        axes[1].legend()
        axes[1].grid(True, alpha=0.3)
        fig.suptitle("Memphis Grit elite pass 8 — SR-stable hold crossfade (~105 µs)")
        fig.tight_layout()
        args.out_png.parent.mkdir(parents=True, exist_ok=True)
        fig.savefig(args.out_png, dpi=140)
        plt.close(fig)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())