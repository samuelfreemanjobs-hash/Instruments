#!/usr/bin/env python3
"""Render short demo WAVs for underground bank categories (evidence folder)."""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from synth_forge.audio_engine import render_samples, write_evidence_wav  # noqa: E402
from synth_forge.underground_bank import DEFAULT_BANK_PATH, load_bank, presets_from_document  # noqa: E402

DEMO_CATEGORIES = [
    "xd_trap_808",
    "xd_dark_trap_pad",
    "xd_phonk_cowbell",
    "phonk_reese",
    "sub_808",
    "dark_trap_pad",
    "phonk_cowbell",
    "memphis_lead",
]


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--bank", type=Path, default=DEFAULT_BANK_PATH)
    parser.add_argument("--out-dir", type=Path, required=True)
    args = parser.parse_args()

    presets = presets_from_document(load_bank(args.bank))
    by_cat: dict[str, object] = {}
    for preset in presets:
        cat = preset.parameters.category
        if cat in DEMO_CATEGORIES and cat not in by_cat:
            by_cat[cat] = preset

    t0 = time.perf_counter()
    rows = []
    for cat, preset in sorted(by_cat.items()):
        wav_path = args.out_dir / f"demo_{cat}.wav"
        metrics = write_evidence_wav(preset.parameters, wav_path)
        rows.append(
            {
                "category": cat,
                "name": preset.name,
                "wav": wav_path.name,
                "peak_dbfs": round(metrics["peak_dbfs"], 3),
                "centroid_hz": round(metrics["spectral_centroid_hz"], 1),
            }
        )

    # CPU proxy: render all presets once
    t_render = time.perf_counter()
    for preset in presets:
        render_samples(preset.parameters, duration=0.35)
    cpu_proxy_ms = (time.perf_counter() - t_render) * 1000

    manifest = {
        "demos": rows,
        "full_bank_preview_ms": round(cpu_proxy_ms, 2),
        "elapsed_ms": round((time.perf_counter() - t0) * 1000, 2),
    }
    args.out_dir.mkdir(parents=True, exist_ok=True)
    (args.out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(json.dumps(manifest, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())