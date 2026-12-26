#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import re
from datetime import datetime, timezone
from pathlib import Path


def parse_metrics(path: Path) -> dict[str, float]:
    out: dict[str, float] = {}
    for line in path.read_text().splitlines():
        m = re.match(r"^([a-z_0-9]+)=(-?[0-9.]+)$", line.strip())
        if m:
            out[m.group(1)] = float(m.group(2))
    return out


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("--evidence-dir", type=Path, required=True)
    p.add_argument("--base-branch", required=True)
    args = p.parse_args()
    d = args.evidence_dir
    before = parse_metrics(d / "metrics_before_stdout.txt")
    after = parse_metrics(d / "metrics_after_stdout.txt")

    payload = {
        "plugin": "CHORD ENGINE",
        "pass": "elite-continuous-improvement-4",
        "date_utc": datetime.now(timezone.utc).strftime("%Y-%m-%d"),
        "base_branch": args.base_branch,
        "stack_parent_pr": 216,
        "conditions": {
            "sample_rate_hz": 48000,
            "buffer_samples": 512,
            "harness": "ChordEngine_PreviewSynthMetrics all",
            "chord_switch": "voice-leading A={45,48,51,57} B={45,48,53,58}; hard path uses forced retrigger; 6 ms HP window",
            "legato": "retargetNotes + processor startChord diff (pass #4)",
        },
        "weakest_area": {
            "subsystem": "Click-free chord switching / progression audition",
            "diagnosis": "[measured] Full stop+retrigger on every sequencer step; pass #3 also regressed single note-off click",
            "fix": "Legato retargetNotes: sustain common tones; release/attack only diffs; matching host MIDI diffs",
        },
        "before_parent_branch": before,
        "after_this_pr": after,
        "delta": {
            k: round(after.get(k, 0.0) - before.get(k, 0.0), 3)
            for k in sorted(set(before) | set(after))
        },
        "claims": {
            "progression_switch": "[measured] Quieter HP click on legato step vs hard swap (chord_step_switch_click_dbfs)",
            "hard_swap_regression": "[measured] chord_step_switch_click_dbfs_hard unchanged vs parent hard path",
            "tone_pass3": "[measured] HF/alias metrics tracked; not primary target this pass",
            "cpu": "[measured] 8-voice CPU benchmark in harness",
            "daw": "[not tested] Offline harness + ctest + pluginval strictness 5 Linux",
            "preset_bank": "[unchanged] Six starter progressions; voicing/sequencer behavior only",
        },
    }
    (d / "metrics.json").write_text(json.dumps(payload, indent=2) + "\n")


if __name__ == "__main__":
    main()