#!/usr/bin/env python3
"""CLI entry: run the full Instruments QA pipeline (CI parity + optional SaaS)."""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import replace
from pathlib import Path

OPS = Path(__file__).resolve().parent
sys.path.insert(0, str(OPS))

from business_pipeline import PROFILES, PipelineConfig, run_pipeline  # noqa: E402


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run monorepo business / QA pipeline")
    parser.add_argument(
        "--profile",
        choices=list(PROFILES.keys()),
        default="ci",
        help=(
            "ci=local full; ci-verify=tests only; factory=plugin-factory build+QA+ship "
            "(or APC vst/ when --plugin is set); factory-apc=factory+plugin alias; "
            "factory-audio=WAV analyze; release=monorepo ci + factory + ship; full=+ SaaS"
        ),
    )
    parser.add_argument(
        "--plugin",
        metavar="NAME",
        help="PascalCase plugin under vst/ (factory-apc / factory-audio; also factory --plugin)",
    )
    parser.add_argument("--no-stop-on-fail", action="store_true")
    parser.add_argument("--with-saas", action="store_true", help="Include Disklordz npm build (full profile)")
    args = parser.parse_args(argv)

    cfg = replace(PROFILES[args.profile])
    if args.with_saas:
        cfg = replace(cfg, disklordz_web=True)
    apc_via_factory = args.profile == "factory" and bool(args.plugin)
    if args.profile in ("factory-apc", "factory-audio") or apc_via_factory:
        if not args.plugin:
            print(f"{args.profile} profile requires --plugin <PascalCaseName>", file=sys.stderr)
            return 2
        cfg = replace(
            cfg,
            factory_plugin=args.plugin,
            factory_build=False,
            factory_artefacts=False,
            factory_pluginval=False,
            factory_ship=False,
        )

    run = run_pipeline(args.profile, cfg, stop_on_fail=not args.no_stop_on_fail)
    print(json.dumps(run.to_dict(), indent=2))
    for stage in run.stages:
        mark = "PASS" if stage.ok else "FAIL"
        print(f"[{mark}] {stage.stage.value} ({stage.duration_s:.1f}s)")
    return 0 if run.ok else 1


if __name__ == "__main__":
    raise SystemExit(main())