#!/usr/bin/env python3
"""Render weekly full-kit candidates + ZIP + neutral policy scan (no Woo publish)."""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
FACTORY = SCRIPT_DIR.parent
ROOT = FACTORY.parents[1]
sys.path.insert(0, str(SCRIPT_DIR))

from factory_neutral_policy import scan_catalog, scan_kit_paths  # noqa: E402
from kit_output_qa import scan_kit  # noqa: E402

LICENSE = FACTORY / "products" / "LICENSE.txt"


def _zip_dir(dest_zip: Path, src_dir: Path) -> None:
    dest_zip.parent.mkdir(parents=True, exist_ok=True)
    subprocess.check_call(["zip", "-qr", str(dest_zip), "."], cwd=src_dir)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--catalog", type=Path, default=FACTORY / "products" / "catalog.json")
    parser.add_argument("--out-root", type=Path, required=True)
    parser.add_argument("--sku", action="append", dest="skus", help="Only build these SKUs")
    parser.add_argument("--skip-qa", action="store_true")
    args = parser.parse_args()

    catalog = json.loads(args.catalog.read_text())
    products = [p for p in catalog["products"] if p.get("candidateOnly")]
    if args.skus:
        want = set(args.skus)
        products = [p for p in products if p["sku"] in want]
    if not products:
        print("no candidate products to render", file=sys.stderr)
        return 1

    cat_violations = scan_catalog(args.catalog)
    if cat_violations:
        for ctx, hit in cat_violations:
            print(f"NEUTRAL FAIL catalog {ctx}: {hit}", file=sys.stderr)
        return 1

    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    work = args.out_root / f"weekly-{stamp}"
    work.mkdir(parents=True, exist_ok=True)
    summary: list[dict] = []

    for p in products:
        sku = p["sku"]
        dest = work / sku
        dest.mkdir(parents=True, exist_ok=True)
        cmd = [
            sys.executable,
            str(SCRIPT_DIR / "phonk_kit_factory.py"),
            "--out",
            str(dest),
            "--mode",
            p.get("factoryMode") or "memphis_underground",
            "--kit-size",
            p.get("kitSize", "full"),
            "--seed",
            str(p.get("seed", 0)),
        ]
        subprocess.check_call(cmd)

        manifest_path = dest / "manifest.json"
        manifest = json.loads(manifest_path.read_text())

        if not args.skip_qa:
            issues = scan_kit(dest)
            if issues:
                for item in issues:
                    print(f"QA FAIL {item.path}: {item.message}", file=sys.stderr)
                return 1
            kit_hits = scan_kit_paths(dest)
            if kit_hits:
                for ctx, hit in kit_hits:
                    print(f"NEUTRAL FAIL {ctx}: {hit}", file=sys.stderr)
                return 1

        (dest / "woo_product.json").write_text(
            json.dumps(
                {
                    "sku": sku,
                    "title": p["title"],
                    "type": p["type"],
                    "candidateOnly": True,
                    "catalogVersion": catalog.get("version", 1),
                },
                indent=2,
            )
        )
        readme = [
            p["title"],
            f"SKU: {sku}",
            f"Generated: {stamp} (UTC)",
            f"Factory mode: {p.get('factoryMode')}",
            f"Seed: {p.get('seed')}",
            "",
            "CANDIDATE ONLY — synthesized procedural audio for internal listening.",
            "Not for publication or resale until approved.",
            "",
            "See LICENSE.txt for usage terms.",
        ]
        (dest / "README.txt").write_text("\n".join(readme))
        (dest / "LICENSE.txt").write_text(LICENSE.read_text())

        zip_path = args.out_root / f"{sku}.zip"
        _zip_dir(zip_path, dest)
        summary.append(
            {
                "sku": sku,
                "title": p["title"],
                "factoryMode": manifest.get("factoryMode"),
                "seed": manifest.get("seed"),
                "fusionMacros": manifest.get("fusionMacros"),
                "oneShotCount": manifest.get("oneShotCount"),
                "loopCount": manifest.get("loopCount"),
                "textureLoops": len(manifest.get("textureLoops") or []),
                "zip": str(zip_path),
            }
        )
        print(f"built {sku} -> {zip_path}")

    (work / "weekly-summary.json").write_text(json.dumps({"stamp": stamp, "kits": summary}, indent=2))
    print(json.dumps({"work": str(work), "kits": summary}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())