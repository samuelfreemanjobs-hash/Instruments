"""Pass #7: factory trap/phonk preset depth + cutoff glide subdivision safety."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from elite_pass_measure import (  # noqa: E402
    CLI,
    cutoff_zipper_db,
    preset_trap_phonk_depth_score,
    read_mono_wav,
    render_cutoff_ramp,
)

PASS7_BASELINE = ROOT / "docs" / "elite-pass" / "pass7" / "metrics_baseline.json"
DEPTH_GOAL = 85.0
MIN_DEPTH_GAIN = 3.0


def _ensure_cli() -> None:
    if CLI.is_file():
        return
    subprocess.check_call(
        ["cmake", "--build", str(ROOT / "build"), "-j", "--target", "TrapLordSynthRenderCLI"],
        cwd=ROOT,
    )


def test_trap_phonk_depth_score_meets_goal() -> None:
    baseline = float(
        json.loads(PASS7_BASELINE.read_text(encoding="utf-8"))["area_values"]["trap_phonk_depth_score"]
    )
    score = preset_trap_phonk_depth_score()
    assert score >= DEPTH_GOAL, f"trap_phonk_depth_score {score:.2f} < goal {DEPTH_GOAL}"
    assert score >= baseline + MIN_DEPTH_GAIN, (
        f"depth score {score:.2f} vs baseline {baseline:.2f} (want +{MIN_DEPTH_GAIN})"
    )


def test_cutoff_zipper_holds_pass6_level() -> None:
    _ensure_cli()
    pass6 = float(
        json.loads((ROOT / "docs" / "elite-pass" / "pass6" / "metrics_after.json").read_text(encoding="utf-8"))[
            "area_values"
        ]["cutoff_zipper_db"]
    )
    wav = ROOT / "build" / "_pass7_zipper.wav"
    render_cutoff_ramp(wav)
    zipper = cutoff_zipper_db(*read_mono_wav(wav))
    assert zipper <= pass6 + 1.0, f"cutoff zipper regressed {zipper:.2f} vs pass6 {pass6:.2f}"


if __name__ == "__main__":
    test_trap_phonk_depth_score_meets_goal()
    test_cutoff_zipper_holds_pass6_level()
    print("test_preset_depth_pass7: OK")