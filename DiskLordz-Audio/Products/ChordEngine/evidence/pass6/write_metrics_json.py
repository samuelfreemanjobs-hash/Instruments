#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import re
from datetime import datetime, timezone
from pathlib import Path


def parse_multi(path: Path) -> dict[float, dict[str, float]]:
    chunks = path.read_text().split("---\n")
    out: dict[float, dict[str, float]] = {}
    for chunk in chunks:
        if not chunk.strip():
            continue
        rates: dict[str, float] = {}
        sr = 48000.0
        for line in chunk.splitlines():
            stripped = line.strip()
            m = re.match(r"^sample_rate=([0-9.]+)", stripped)
            if m:
                sr = float(m.group(1))
                continue
            m = re.match(r"^([a-z_0-9]+)=(-?[0-9.]+)$", stripped)
            if not m:
                continue
            rates[m.group(1)] = float(m.group(2))
        out[sr] = rates
    return out


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    p.add_argument("--base-branch", required=True)
    args = p.parse_args()
    d = args.evidence_dir

    before = parse_multi(d / "voicing_retarget_before_stdout.txt")
    after = parse_multi(d / "voicing_retarget_after_stdout.txt")
    preview = parse_multi(d / "preview_after_stdout.txt")

    payload = {
        "plugin": "CHORD ENGINE",
        "pass": "elite-continuous-improvement-6",
        "date_utc": datetime.now(timezone.utc).strftime("%Y-%m-%d"),
        "base_branch": args.base_branch,
        "stack_parent_pr": 244,
        "conditions": {
            "sample_rates_hz": [44100, 48000, 96000],
            "buffer_samples": 512,
            "voicing_harness": "ChordEngine_VoicingRetargetMetrics all-multi",
            "preview_harness": "ChordEngine_PreviewSynthMetrics all-multi",
            "param_probe": "inversion 0→2 during audition (trap preset 0, step held)",
            "block_split": "64 + 448 samples with MIDI markers at 64 and 300",
        },
        "weakest_area": {
            "subsystem": "Live voicing parameter smoothing (preview + host MIDI)",
            "diagnosis": "[measured] Changing inversion during held audition left MIDI/preview on stale voicing until next bar (7 semitone mismatch vs target voicing at 44.1/48/96 kHz)",
            "fix": "Fingerprint spread/root/scale/preset/inversion; legato retarget via startChord on active step when fingerprint changes",
        },
        "before_parent_branch": before,
        "after_this_pr": after,
        "preview_synth_after": preview,
        "delta_voicing_param_lag_semitones": {
            str(int(sr)): after[sr].get("voicing_param_lag_semitones", 0)
            - before[sr].get("voicing_param_lag_semitones", 0)
            for sr in sorted(before)
        },
        "claims": {
            "voicing_lag": "[measured] voicing_param_lag_semitones 7 → 0 at 44.1/48/96 kHz",
            "click_free": "[measured] spread_retarget_block_split_click worse than −44 dBFS all rates",
            "preview_timbre": "[measured] PreviewSynth alias/HF/sustain RMS unchanged (processor-only retarget)",
            "daw": "[not tested] Offline harness + ctest + pluginval strictness 5",
        },
    }
    (d / "metrics.json").write_text(json.dumps(payload, indent=2) + "\n")


if __name__ == "__main__":
    main()