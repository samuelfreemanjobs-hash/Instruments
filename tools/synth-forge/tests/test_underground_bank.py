import json
from pathlib import Path

import pytest

from synth_forge.bank_quality import audit_preview_metrics, category_spectral_passes
from synth_forge.semantic_engine import infer_category
from synth_forge.underground_bank import (
    DEFAULT_BANK_PATH,
    UNDERGROUND_SLOTS,
    audit_underground_bank,
    build_underground_bank,
    load_bank,
    presets_from_document,
    write_bank_file,
)


def test_trap_prompt_routing_improved():
    assert infer_category("trap 808 sub bass") == "xd_trap_808"
    assert infer_category("dark trap pad underground") == "xd_dark_trap_pad"
    assert infer_category("phonk cowbell lead memphis") == "xd_phonk_cowbell"
    assert infer_category("underground hip hop pluck") == "xd_pluck"
    assert infer_category("hip hop pluck dark") == "xd_pluck"


def test_underground_bank_build_meets_quotas():
    presets = build_underground_bank(seed=7)
    audit = audit_underground_bank(presets)
    assert audit["preset_count"] == sum(q for _, _, q in UNDERGROUND_SLOTS)
    assert audit["ok"] is True


@pytest.mark.parametrize(
    "category",
    [
        "xd_trap_808",
        "xd_phonk_cowbell",
        "sub_808",
        "phonk_cowbell",
    ],
)
def test_category_spectral_gates(category: str):
    presets = build_underground_bank(seed=99)
    sample = next(p for p in presets if p.parameters.category == category)
    ok, metrics = category_spectral_passes(sample.parameters)
    assert ok, metrics


def test_committed_factory_bank_passes_audit():
    if not DEFAULT_BANK_PATH.is_file():
        write_bank_file(DEFAULT_BANK_PATH, seed=20261214)
    doc = load_bank(DEFAULT_BANK_PATH)
    presets = presets_from_document(doc)
    structural = audit_underground_bank(presets)
    preview = audit_preview_metrics(presets)
    assert structural["ok"], structural
    assert preview["ok"], preview
    assert doc["version"] == 1


def test_factory_bank_json_stable_schema():
    path = DEFAULT_BANK_PATH
    doc = json.loads(path.read_text(encoding="utf-8"))
    assert "presets" in doc and len(doc["presets"]) >= 100
    assert doc["audit"]["ok"] is True