"""Pass #6: cutoff automation smoothing — offline regressions."""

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
    read_mono_wav,
    render_cutoff_ramp,
    render_scenario,
    alias_residual_db,
    click_onset_db,
)

PASS5_METRICS = ROOT / "docs" / "elite-pass" / "pass5" / "metrics_after.json"
PASS6_BASELINE_ZIPPER = float(
    json.loads((ROOT / "docs" / "elite-pass" / "pass6" / "metrics_baseline.json").read_text(encoding="utf-8"))[
        "area_values"
    ]["cutoff_zipper_db"]
)
MIN_ZIPPER_IMPROVEMENT_DB = 8.0
PLUCK_CLICK_PASS5 = -23.52626109760303
PHONK_CLICK_PASS5 = -30.573004373767994


def _ensure_cli() -> None:
    if CLI.is_file():
        return
    subprocess.check_call(
        ["cmake", "--build", str(ROOT / "build"), "-j", "--target", "TrapLordSynthRenderCLI"],
        cwd=ROOT,
    )


def test_cutoff_zipper_improved_vs_pass5() -> None:
    _ensure_cli()
    wav = ROOT / "build" / "_pass6_zipper.wav"
    render_cutoff_ramp(wav)
    zipper = cutoff_zipper_db(*read_mono_wav(wav))
    assert zipper <= PASS6_BASELINE_ZIPPER - MIN_ZIPPER_IMPROVEMENT_DB, (
        f"cutoff zipper {zipper:.2f} dB vs pass5 baseline {PASS6_BASELINE_ZIPPER:.2f} dB "
        f"(want >= {MIN_ZIPPER_IMPROVEMENT_DB:.0f} dB improvement)"
    )
    assert zipper <= -48.0, f"cutoff zipper {zipper:.2f} dB did not meet stretch gate -48 dB"


def test_envelope_pluck_click_not_regressed() -> None:
    _ensure_cli()
    wav = ROOT / "build" / "_pass6_pluck.wav"
    render_scenario("envelope_pluck", "envelope_pluck.json", 64, 1.2, wav)
    click = click_onset_db(*read_mono_wav(wav))
    assert click <= PLUCK_CLICK_PASS5 + 1.5, (
        f"envelope_pluck click regressed: {click:.2f} dB vs pass5 {PLUCK_CLICK_PASS5:.2f} dB"
    )


def test_phonk_onset_not_regressed() -> None:
    _ensure_cli()
    wav = ROOT / "build" / "_pass6_phonk.wav"
    render_scenario("phonk_dist_808", "phonk_dist_808.json", 40, 2.0, wav)
    click = click_onset_db(*read_mono_wav(wav))
    assert click <= PHONK_CLICK_PASS5 + 1.0, f"phonk_dist_808 click regressed: {click:.2f} dB"


def test_alias_lead_probes_not_regressed() -> None:
    if not PASS5_METRICS.is_file():
        return
    _ensure_cli()
    baseline = {
        s["name"]: float(s["alias_residual_db"])
        for s in json.loads(PASS5_METRICS.read_text(encoding="utf-8"))["scenarios"]
    }
    for name, probe, midi in (
        ("alias_supersaw", "alias_supersaw.json", 96),
        ("alias_wavetable", "alias_wavetable.json", 90),
    ):
        wav = ROOT / "build" / f"_pass6_{name}.wav"
        render_scenario(name, probe, midi, 2.5, wav)
        x, sr = read_mono_wav(wav)
        f0 = 440.0 * (2.0 ** ((midi - 69) / 12.0))
        residual, _ = alias_residual_db(x, sr, f0)
        assert residual <= baseline[name] + 1.0, (
            f"{name} alias regression: {residual:.2f} dB vs pass5 {baseline[name]:.2f} dB"
        )


if __name__ == "__main__":
    test_cutoff_zipper_improved_vs_pass5()
    test_envelope_pluck_click_not_regressed()
    test_phonk_onset_not_regressed()
    test_alias_lead_probes_not_regressed()
    print("test_cutoff_zipper_pass6: OK")