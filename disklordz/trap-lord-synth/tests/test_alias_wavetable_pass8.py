"""Pass #8: high-note wavetable alias residual improves at 44.1 / 48 / 96 kHz."""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from elite_pass_measure import (  # noqa: E402
    CLI,
    PROBE_DIR,
    alias_residual_db,
    read_mono_wav,
    render_scenario,
)

SAMPLE_RATES = (44100, 48000, 96000)
PASS8_BASELINE = ROOT / "docs" / "elite-pass" / "pass8" / "metrics_baseline.json"
MIN_GAIN_DB = 1.0


def _ensure_cli() -> None:
    if CLI.is_file():
        return
    subprocess.check_call(
        ["cmake", "--build", str(ROOT / "build"), "-j", "--target", "TrapLordSynthRenderCLI"],
        cwd=ROOT,
    )


def test_alias_wavetable_improves_all_sample_rates() -> None:
    _ensure_cli()
    assert PASS8_BASELINE.is_file(), "run pass8 baseline metrics first"
    baseline = {
        s["name"]: float(s["alias_residual_db"])
        for s in json.loads(PASS8_BASELINE.read_text(encoding="utf-8"))["scenarios"]
    }
    base_wt = baseline["alias_wavetable"]
    out_dir = ROOT / "build" / "_pass8_alias_sr"
    out_dir.mkdir(parents=True, exist_ok=True)
    for sr in SAMPLE_RATES:
        wav = out_dir / f"alias_wavetable_{sr}.wav"
        render_scenario("alias_wavetable", "alias_wavetable.json", 90, 2.5, wav, sample_rate=sr)
        x, file_sr = read_mono_wav(wav)
        assert file_sr == sr, f"render sample rate mismatch: {file_sr} vs {sr}"
        f0 = 440.0 * (2.0 ** ((90 - 69) / 12.0))
        residual, _ = alias_residual_db(x, file_sr, f0)
        gain_db = residual - base_wt
        assert gain_db <= -MIN_GAIN_DB, (
            f"alias_wavetable at {sr} Hz: residual {residual:.2f} dB vs pass8 baseline {base_wt:.2f} "
            f"(want >= +{MIN_GAIN_DB:.1f} dB improvement, got {gain_db:+.2f} dB)"
        )


if __name__ == "__main__":
    test_alias_wavetable_improves_all_sample_rates()
    print("test_alias_wavetable_pass8: OK")