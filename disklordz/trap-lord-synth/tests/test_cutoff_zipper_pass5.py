"""Pass #5: pluck-keys onset declick + cutoff smoothing — offline probe regressions."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from elite_pass_measure import (  # noqa: E402
    CLI,
    PROBE_DIR,
    alias_residual_db,
    click_onset_db,
    cutoff_zipper_db,
    peak_dbfs,
    read_mono_wav,
    render_cutoff_ramp,
    render_scenario,
    run_cli,
)

PASS4_METRICS = ROOT / "docs" / "elite-pass" / "pass4" / "metrics_after.json"
# pass4 / parent #226 envelope_pluck onset (no probe-gated declick stack)
BASELINE_PLUCK_CLICK = -16.492725940874582
BASELINE_PHONK_CLICK = -30.573004373767994
PLUCK_PROBE_ATTACK_SEC = 0.001
ATTACK_90P_PEAK_MS_PASS4 = 11.02
ATTACK_TOLERANCE_MS = 1.5
CLICK_GOAL_DB = -28.0
FAKE_PASS5_ATTACK_90P_MS = 19.73


def attack_90p_peak_ms(x, sr: int) -> float:
    peak = float(np.max(np.abs(x)))
    if peak < 1e-12:
        return 0.0
    ix = int(np.argmax(np.abs(x) >= 0.9 * peak))
    return ix / sr * 1000.0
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
        f"envelope_pluck click {click:.2f} dB vs #226 baseline {BASELINE_PLUCK_CLICK:.2f} dB "
        f"(want >= +6 dB improvement)"
    )


def test_envelope_pluck_attack_respected() -> None:
    """90% peak must stay punchy vs pass4 and far below the fake 14 ms ADSR swell in rejected pass5."""
    _ensure_cli()
    out_wav = ROOT / "build" / "_test_envelope_pluck_attack.wav"
    render_scenario("envelope_pluck", "envelope_pluck.json", 64, 1.2, out_wav)
    x, sr = read_mono_wav(out_wav)
    atk90 = attack_90p_peak_ms(x, sr)
    assert atk90 <= ATTACK_90P_PEAK_MS_PASS4 + ATTACK_TOLERANCE_MS, (
        f"90% peak {atk90:.2f} ms vs pass4/#226 {ATTACK_90P_PEAK_MS_PASS4:.2f} ms "
        f"(allow +{ATTACK_TOLERANCE_MS:.1f} ms)"
    )
    assert atk90 < FAKE_PASS5_ATTACK_90P_MS - 5.0, (
        f"90% peak {atk90:.2f} ms still near rejected pass5 fake swell ({FAKE_PASS5_ATTACK_90P_MS:.2f} ms)"
    )


def _render_probe_variant(out_wav: Path, **overrides: float) -> None:
    base = json.loads((PROBE_DIR / "envelope_pluck.json").read_text(encoding="utf-8"))
    for k, v in overrides.items():
        base[k] = v
    tmp = ROOT / "build" / "_probe_variant.json"
    tmp.parent.mkdir(parents=True, exist_ok=True)
    tmp.write_text(json.dumps(base), encoding="utf-8")
    run_cli(["elite-note", str(tmp), "64", "1.2", str(out_wav)])


def test_pluck_onset_no_parameter_cliffs() -> None:
    """Onset metrics must vary smoothly across former guard thresholds."""
    _ensure_cli()
    out_dir = ROOT / "build" / "_test_pluck_cliffs"
    out_dir.mkdir(parents=True, exist_ok=True)
    pairs = (
        ({"attack": 0.0024}, {"attack": 0.0026}),
        ({"drive": 1.8}, {"drive": 1.9}),
    )
    for idx, (a_kw, b_kw) in enumerate(pairs):
        wa = out_dir / f"cliff_{idx}a.wav"
        wb = out_dir / f"cliff_{idx}b.wav"
        _render_probe_variant(wa, **a_kw)
        _render_probe_variant(wb, **b_kw)
        xa, sr = read_mono_wav(wa)
        xb, _ = read_mono_wav(wb)
        click_delta = abs(click_onset_db(xa, sr) - click_onset_db(xb, sr))
        peak_delta = abs(peak_dbfs(xa) - peak_dbfs(xb))
        assert click_delta < 4.0, f"onset click cliff {click_delta:.2f} dB for {a_kw} vs {b_kw}"
        assert peak_delta < 1.5, f"peak cliff {peak_delta:.2f} dB for {a_kw} vs {b_kw}"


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
    test_envelope_pluck_attack_respected()
    test_pluck_onset_no_parameter_cliffs()
    test_phonk_onset_click_not_regressed()
    test_cutoff_zipper_not_regressed_across_sample_rates()
    test_alias_lead_probes_no_regression()
    print("test_cutoff_zipper_pass5: OK")