"""Audio + spectral gates for underground factory presets."""

from __future__ import annotations

from synth_forge.audio_engine import measure_audio, render_samples
from synth_forge.models import SynthParameters
from synth_forge.safety import MAX_EVIDENCE_PEAK_DBFS

# category substring -> (centroid min Hz, centroid max Hz, min peak linear)
SPECTRAL_GATES: list[tuple[str, float, float, float]] = [
    ("trap_808", 40.0, 320.0, 0.02),
    ("sub_808", 40.0, 320.0, 0.02),
    ("xd_trap_808", 40.0, 320.0, 0.02),
    ("phonk_cowbell", 650.0, 9000.0, 0.02),
    ("xd_phonk_cowbell", 650.0, 9000.0, 0.02),
    ("dark_trap_pad", 90.0, 3200.0, 0.015),
    ("xd_dark_trap_pad", 90.0, 3200.0, 0.015),
    ("xd_pluck", 350.0, 5500.0, 0.02),
    ("fm_pluck", 350.0, 5500.0, 0.02),
    ("phonk_reese", 80.0, 7500.0, 0.02),
    ("memphis_lead", 400.0, 4500.0, 0.02),
]


def _gate_for_category(category: str) -> tuple[float, float, float] | None:
    cat = category.lower()
    for needle, lo, hi, peak_min in SPECTRAL_GATES:
        if needle in cat:
            return lo, hi, peak_min
    return None


def category_spectral_passes(params: SynthParameters) -> tuple[bool, dict[str, float]]:
    samples = render_samples(params)
    metrics = measure_audio(samples, clamp_peak=False)
    peak_lin = 10 ** (metrics["peak_dbfs"] / 20.0)
    gate = _gate_for_category(params.category)
    if gate is None:
        ok = peak_lin >= 0.01 and metrics["peak_dbfs"] <= MAX_EVIDENCE_PEAK_DBFS
        return ok, metrics
    lo, hi, peak_min = gate
    centroid = metrics["spectral_centroid_hz"]
    ok = lo <= centroid <= hi and peak_lin >= peak_min
    ok = ok and metrics["peak_dbfs"] <= MAX_EVIDENCE_PEAK_DBFS
    return ok, metrics


def audit_preview_metrics(presets: list) -> dict[str, object]:
    """Run spectral gates on one preset per category."""
    seen: set[str] = set()
    rows: list[dict[str, object]] = []
    failures = 0
    for preset in presets:
        cat = preset.parameters.category
        if cat in seen:
            continue
        seen.add(cat)
        ok, metrics = category_spectral_passes(preset.parameters)
        if not ok:
            failures += 1
        rows.append(
            {
                "category": cat,
                "synth_id": preset.synth_id,
                "pass": ok,
                "peak_dbfs": round(metrics["peak_dbfs"], 2),
                "centroid_hz": round(metrics["spectral_centroid_hz"], 1),
            }
        )
    return {"categories_tested": len(rows), "failures": failures, "rows": rows, "ok": failures == 0}