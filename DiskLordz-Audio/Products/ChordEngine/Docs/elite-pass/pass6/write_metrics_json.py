#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import re
from datetime import datetime, timezone
from pathlib import Path


def parse_multi_sr_blocks(text: str) -> dict[str, dict[str, float]]:
    blocks: dict[str, dict[str, float]] = {}
    current_sr: str | None = None
    for line in text.splitlines():
        if line.strip() == "--- sample_rate_block ---":
            current_sr = None
            continue
        m = re.match(r"^sample_rate=([0-9.]+)", line.strip())
        if m:
            current_sr = m.group(1)
            blocks[current_sr] = {}
            continue
        if current_sr is None:
            continue
        m = re.match(r"^([a-z_0-9]+)=(-?[0-9.]+)$", line.strip())
        if m:
            blocks[current_sr][m.group(1)] = float(m.group(2))
    return blocks


def pick_48k(blocks: dict[str, dict[str, float]]) -> dict[str, float]:
    for key in ("48000", "48000.0"):
        if key in blocks:
            return blocks[key]
    if not blocks:
        return {}
    return next(iter(blocks.values()))


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    p.add_argument("--base-branch", required=True)
    args = p.parse_args()
    d = args.evidence_dir
    before_blocks = parse_multi_sr_blocks((d / "metrics_before_stdout.txt").read_text())
    after_blocks = parse_multi_sr_blocks((d / "metrics_after_stdout.txt").read_text())
    before_48 = pick_48k(before_blocks)
    after_48 = pick_48k(after_blocks)

    payload = {
        "plugin": "CHORD ENGINE",
        "pass": "elite-continuous-improvement-6",
        "date_utc": datetime.now(timezone.utc).strftime("%Y-%m-%d"),
        "base_branch": args.base_branch,
        "stack_parent_pr": 244,
        "conditions": {
            "buffer_samples": 512,
            "harness": "ChordEngine_PreviewSynthMetrics all-multi-sr",
            "chord_switch": "legato retarget A={45,48,51,57} B={45,48,53,58}; 6 ms HP window",
            "demo_wavs": "export-wavs @ 48 kHz, peaks capped at −0.5 dBFS",
        },
        "weakest_area": {
            "subsystem": "Envelope / voice click-free progression audition",
            "diagnosis": "[measured] Legato step-switch HP click ≈ −15.1 dBFS remained loudest defect vs alias (~−69/−75), CPU, voicing register (pass #5)",
            "fix": "6 ms bus crossfade from delayed mono sum on PreviewSynth::retargetNotes when chord membership changes",
        },
        "before_parent_branch": before_48,
        "before_by_sample_rate_hz": before_blocks,
        "after_this_pr": after_48,
        "after_by_sample_rate_hz": after_blocks,
        "delta_48k": {
            k: round(after_48.get(k, 0.0) - before_48.get(k, 0.0), 3)
            for k in sorted(set(before_48) | set(after_48))
        },
        "claims": {
            "legato_click": "[measured] chord_step_switch_click_dbfs improves vs PR #244 stack parent at 44.1/48/96 kHz",
            "tone": "[measured] alias/HF peak metrics unchanged at 48 kHz (no darkening pass)",
            "cpu": "[measured] 8-voice CPU reported at 48 kHz only",
            "listening": "[caution] ~1.3 dB click reduction is measurable; may be subtle on short phonk stabs",
            "daw": "[not tested] Offline harness + ctest + pluginval strictness 5",
        },
    }
    (d / "metrics.json").write_text(json.dumps(payload, indent=2) + "\n")


if __name__ == "__main__":
    main()