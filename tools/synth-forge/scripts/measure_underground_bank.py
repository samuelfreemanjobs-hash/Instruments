#!/usr/bin/env python3
"""Measure SynthForge underground factory bank depth and preview metrics."""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from synth_forge.bank_quality import audit_preview_metrics  # noqa: E402
from synth_forge.semantic_engine import infer_category  # noqa: E402
from synth_forge.underground_bank import (  # noqa: E402
    DEFAULT_BANK_PATH,
    audit_underground_bank,
    load_bank,
    presets_from_document,
    write_bank_file,
)

TRAP_PROMPTS = [
    "trap 808 sub bass",
    "dark trap pad underground",
    "phonk cowbell lead memphis",
    "phonk reese drift bass",
    "underground hip hop pluck",
    "memphis phonk bell",
]

BASELINE_PROMPT_TARGETS = {
    "trap 808 sub bass": "phonk_reese",
    "dark trap pad underground": "luxury_west_coast",
    "phonk cowbell lead memphis": "phonk_reese",
    "phonk reese drift bass": "phonk_reese",
    "underground hip hop pluck": "generic",
    "memphis phonk bell": "phonk_reese",
}


def measure_prompt_routing() -> dict[str, object]:
    rows = []
    wrong = 0
    for prompt in TRAP_PROMPTS:
        cat = infer_category(prompt)
        expect = BASELINE_PROMPT_TARGETS[prompt]
        ok = cat != expect
        if not ok:
            wrong += 1
        rows.append({"prompt": prompt, "category": cat, "legacy_category": expect, "improved": ok})
    return {"prompts_tested": len(rows), "routing_improved_count": len(rows) - wrong, "rows": rows}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bank", type=Path, default=DEFAULT_BANK_PATH)
    parser.add_argument("--write", action="store_true", help="Regenerate bank JSON before measuring")
    parser.add_argument("--json-out", type=Path, default=None)
    args = parser.parse_args()

    t0 = time.perf_counter()
    if args.write or not args.bank.is_file():
        doc = write_bank_file(args.bank)
    else:
        doc = load_bank(args.bank)
    presets = presets_from_document(doc)
    structural = audit_underground_bank(presets)
    preview = audit_preview_metrics(presets)
    routing = measure_prompt_routing()
    report = {
        "bank_path": str(args.bank),
        "preset_count": structural["preset_count"],
        "structural_audit": structural,
        "preview_audit": preview,
        "prompt_routing": routing,
        "elapsed_ms": round((time.perf_counter() - t0) * 1000, 2),
    }
    text = json.dumps(report, indent=2)
    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(text, encoding="utf-8")
    print(text)
    ok = structural.get("ok") and preview.get("ok")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())