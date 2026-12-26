"""Pass #5: pluck-keys onset declick + cutoff smoothing — offline probe regressions."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from elite_pass_measure import (  # noqa: E402
    CLI,
    alias_residual_db,
    click_onset_db,
    cutoff_zipper_db,
    read_mono_wav,
    render_cutoff_ramp,
    render_scenario,
)

PASS4_METRICS = ROOT / "docs" / "elite-pass" / "pass4" / "metrics_after.json"
BASELINE_PLUCK_CLICK = -16.492725940874582
BASELINE_PHONK_CLICK = -30.573004373767994
SAMPLE_RATES = (44100, 48000, 96000)
ALIAS_PROBES = (
    ("alias_supersaw", "alias_supersaw.json", 96),
    ("alias_wavetable", "alias_wavetable.json", 90),
)


def _ensure_cli() -> None:
    if CLI.is_file():
        return
    subprocess.check_call(
        ["cmake", "--build", str(ROOT / "build"), "-j", "--target", "TrapLordSynthRenderCLI"],
        cwd=ROOT,
    )


def test_envelope_pluck_onset_improved() -> None:
    _ensure_cli()
    out_wav = ROOT / "build" / "_test_envelope_pluck.wav"
    render_scenario("envelope_pluck", "envelope_pluck.json", 64, 1.2, out_wav)
    x, sr = read_mono_wav(out_wav)
    click = click_onset_db(x, sr)
    assert click <= BASELINE_PLUCK_CLICK - 6.0, (
        f"envelope_pluck click {click:.2f} dB vs baseline {BASELINE_PLUCK_CLICK:.2f} dB "
        f"(want >= +6 dB improvement)"
    )
    if PASS4_METRICS.is_file():
        baseline = json.loads(PASS4_METRICS.read_text(encoding="utf-8"))
        stored = next(s for s in baseline["scenarios"] if s["name"] == "envelope_pluck")["click_onset_db"]
        assert click <= float(stored) - 6.0, f"not improved vs pass4 stored {stored:.2f} dB"


def test_phonk_onset_click_not_regressed() -> None:
    _ensure_cli()
    out_wav = ROOT / "build" / "_test_phonk_click.wav"
    render_scenario("phonk_dist_808", "phonk_dist_808.json", 40, 2.0, out_wav)
    x, sr = read_mono_wav(out_wav)
    click = click_onset_db(x, sr)
    assert click <= BASELINE_PHONK_CLICK + 1.0, (
        f"phonk_dist_808 click regressed: {click:.2f} dB vs pass4 {BASELINE_PHONK_CLICK:.2f} dB"
    )


def test_cutoff_zipper_not_regressed_across_sample_rates() -> None:
    _ensure_cli()
    if not PASS4_METRICS.is_file():
        return
    baseline_zip = float(json.loads(PASS4_METRICS.read_text(encoding="utf-8"))["area_values"]["cutoff_zipper_db"])
    out_dir = ROOT / "build" / "_test_cutoff_sr"
    out_dir.mkdir(parents=True, exist_ok=True)
    for sr in SAMPLE_RATES:
        wav = out_dir / f"cutoff_sweep_{sr}.wav"
        render_cutoff_ramp(wav, sample_rate=sr)
        x, file_sr = read_mono_wav(wav)
        zipper = cutoff_zipper_db(x, file_sr)
        assert zipper <= baseline_zip + 2.0, f"cutoff zipper regression at {sr} Hz: {zipper:.2f} dB"


def test_alias_lead_probes_no_regression() -> None:
    _ensure_cli()
    if not PASS4_METRICS.is_file():
        return
    baseline = {
        s["name"]: float(s["alias_residual_db"])
        for s in json.loads(PASS4_METRICS.read_text(encoding="utf-8"))["scenarios"]
    }
    out_dir = ROOT / "build" / "_test_alias_regress"
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, probe, midi in ALIAS_PROBES:
        wav = out_dir / f"{name}.wav"
        render_scenario(name, probe, midi, 2.5, wav)
        x, sr = read_mono_wav(wav)
        f0 = 440.0 * (2.0 ** ((midi - 69) / 12.0))
        residual, _ = alias_residual_db(x, sr, f0)
        base = baseline[name]
        assert residual <= base + 1.0, (
            f"{name} alias regression: {residual:.2f} dB vs pass4 {base:.2f} dB (allow +1 dB)"
        )


if __name__ == "__main__":
    test_envelope_pluck_onset_improved()
    test_phonk_onset_click_not_regressed()
    test_cutoff_zipper_not_regressed_across_sample_rates()
    test_alias_lead_probes_no_regression()
    print("test_cutoff_zipper_pass5: OK")