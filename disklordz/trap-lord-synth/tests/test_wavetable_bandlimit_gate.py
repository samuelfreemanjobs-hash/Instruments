"""Regression: high-note wavetable morph stays band-limited (no naive OS half-step bypass)."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from elite_pass_measure import (  # noqa: E402
    CLI,
    SR,
    alias_residual_db,
    read_mono_wav,
    render_scenario,
)

ALIAS_WAVETABLE_JSON = ROOT / "docs" / "elite-pass" / "pass4" / "wav" / "after" / "alias_wavetable.wav"


def _ensure_cli() -> None:
    if CLI.is_file():
        return
    subprocess.check_call(
        ["cmake", "--build", str(ROOT / "build"), "-j", "--target", "TrapLordSynthRenderCLI"],
        cwd=ROOT,
    )


def test_alias_wavetable_bandlimited_residual() -> None:
    _ensure_cli()
    out_wav = ROOT / "build" / "_test_alias_wavetable.wav"
    render_scenario("alias_wavetable", "alias_wavetable.json", 90, 2.5, out_wav)
    x, sr = read_mono_wav(out_wav)
    assert sr == SR
    f0 = 440.0 * (2.0 ** ((90 - 69) / 12.0))
    residual_db, _ = alias_residual_db(x, sr, f0)
    # Parent baseline ~−23.21 dB; pass #4 target keeps lead probe materially improved.
    assert residual_db <= -20.0, f"alias_wavetable residual {residual_db:.2f} dB (expected <= -20)"
    baseline = json.loads(
        (ROOT / "docs" / "elite-pass" / "pass4" / "metrics_baseline.json").read_text(encoding="utf-8")
    )
    base = next(s for s in baseline["scenarios"] if s["name"] == "alias_wavetable")["alias_residual_db"]
    assert residual_db <= base - 2.0, (
        f"alias_wavetable not improved vs baseline {base:.2f} dB (got {residual_db:.2f} dB, want >= +2 dB)"
    )


if __name__ == "__main__":
    test_alias_wavetable_bandlimited_residual()
    print("test_wavetable_bandlimit_gate: OK")