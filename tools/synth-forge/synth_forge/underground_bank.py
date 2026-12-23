"""Trap / phonk / underground hip-hop factory bank builder + audit."""

from __future__ import annotations

import hashlib
import json
import random
import time
from pathlib import Path
from typing import Any

from synth_forge.generator import _mutate, generate_batch
from synth_forge.models import Preset, SynthParameters
from synth_forge.safety import clamp_for_hardware
from synth_forge.xd_profiles import XD_PROFILES, apply_xd_profile
from synth_forge.zen_forge_presets import ZEN_PROFILES, apply_zen_profile, procedural_name

FACTORY_BANK_VERSION = 1
DEFAULT_BANK_PATH = (
    Path(__file__).resolve().parent / "data" / "factory" / "underground_bank.json"
)

# (synth_id, category key, target count)
UNDERGROUND_SLOTS: list[tuple[str, str, int]] = [
    ("minilogue_xd", "xd_trap_808", 16),
    ("minilogue_xd", "xd_dark_trap_pad", 12),
    ("minilogue_xd", "xd_phonk_cowbell", 10),
    ("minilogue_xd", "xd_pluck", 10),
    ("minilogue_xd", "phonk_reese", 10),
    ("zenology", "sub_808", 16),
    ("zenology", "dark_trap_pad", 12),
    ("zenology", "phonk_cowbell", 10),
    ("zenology", "memphis_lead", 10),
    ("zenology", "fm_pluck", 10),
]

MAX_GENERATION_ATTEMPTS = 160


def _quantize_fingerprint(params: SynthParameters) -> tuple[float, ...]:
    return tuple(round(v, 2) for v in params.to_timbre_vector())


def _profile_rules(synth_id: str, category: str) -> dict[str, tuple[float, float]] | None:
    if synth_id == "minilogue_xd" and category in XD_PROFILES:
        return XD_PROFILES[category]
    if synth_id == "zenology" and category in ZEN_PROFILES:
        return ZEN_PROFILES[category]
    return None


def _seed_preset(synth_id: str, category: str, rng: random.Random) -> SynthParameters:
    if synth_id == "zenology":
        return apply_zen_profile(category, rng)
    if category in XD_PROFILES:
        return apply_xd_profile(SynthParameters(category=category), category, rng)
    batch = generate_batch(synth_id, 1, category=category, seed=rng.randint(0, 2**31 - 1))
    return batch[0].parameters


def _is_diverse_enough(candidate: SynthParameters, existing: list[SynthParameters]) -> bool:
    if not existing:
        return True
    cfp = _quantize_fingerprint(candidate)
    return not any(_quantize_fingerprint(p) == cfp for p in existing)


def _random_in_profile(
    category: str, rules: dict[str, tuple[float, float]], rng: random.Random
) -> SynthParameters:
    data = SynthParameters(category=category).model_dump()
    for name, (lo, hi) in rules.items():
        data[name] = lo + rng.random() * (hi - lo)
    return clamp_for_hardware(SynthParameters.model_validate(data))


def _mutate_diverse(
    synth_id: str,
    category: str,
    existing: list[SynthParameters],
    rng: random.Random,
) -> SynthParameters:
    rules = _profile_rules(synth_id, category)
    for attempt in range(MAX_GENERATION_ATTEMPTS):
        if rules:
            candidate = _random_in_profile(category, rules, rng)
        else:
            base = _seed_preset(synth_id, category, rng)
            candidate = base
            for _ in range(1 + attempt // 20):
                candidate = _mutate(candidate, sigma=0.12 + attempt * 0.002, rng=rng)
            candidate = SynthParameters.model_validate({**candidate.model_dump(), "category": category})
        if _is_diverse_enough(candidate, existing):
            return candidate
    raise RuntimeError(
        f"could not diversify preset for {synth_id}/{category} after {MAX_GENERATION_ATTEMPTS} tries"
    )


def build_underground_bank(
    *,
    seed: int = 20261214,
    slots: list[tuple[str, str, int]] | None = None,
) -> list[Preset]:
    rng = random.Random(seed)
    slots = slots or UNDERGROUND_SLOTS
    presets: list[Preset] = []
    by_slot: dict[tuple[str, str], list[SynthParameters]] = {}

    for synth_id, category, quota in slots:
        key = (synth_id, category)
        by_slot[key] = []
        idx = 0
        while len(by_slot[key]) < quota:
            params = _mutate_diverse(synth_id, category, by_slot[key], rng)
            params = SynthParameters.model_validate({**params.model_dump(), "category": category})
            by_slot[key].append(params)
            idx += 1
            if synth_id == "zenology":
                name = procedural_name(category, idx)
            else:
                tag = category.replace("xd_", "").replace("_", " ").title()[:12]
                name = f"UG {tag} {idx:02d}"
            presets.append(
                Preset(
                    name=name,
                    synth_id=synth_id,
                    parameters=params,
                )
            )
        if len(by_slot[key]) < quota:
            raise RuntimeError(f"under-filled slot {synth_id}/{category}: {len(by_slot[key])}/{quota}")

    return presets


def clamp_to_profile(
    params: SynthParameters, rules: dict[str, tuple[float, float]]
) -> SynthParameters:
    data = params.model_dump()
    for name, (lo, hi) in rules.items():
        if name in data:
            data[name] = max(lo, min(hi, float(data[name])))
    return SynthParameters.model_validate(data)


def parameter_in_profile_range(
    params: SynthParameters,
    rules: dict[str, tuple[float, float]],
    *,
    slack: float = 0.06,
) -> bool:
    data = params.model_dump()
    for name, (lo, hi) in rules.items():
        if name not in data:
            continue
        val = float(data[name])
        if val < lo - slack or val > hi + slack:
            return False
    return True


def audit_underground_bank(presets: list[Preset]) -> dict[str, Any]:
    counts: dict[str, int] = {}
    by_synth: dict[str, int] = {}
    range_violations: list[dict[str, str]] = []
    fingerprints: list[str] = []
    duplicate_pairs = 0

    for p in presets:
        cat = p.parameters.category
        counts[cat] = counts.get(cat, 0) + 1
        by_synth[p.synth_id] = by_synth.get(p.synth_id, 0) + 1
        rules = _profile_rules(p.synth_id, cat)
        if rules and not parameter_in_profile_range(p.parameters, rules):
            range_violations.append({"id": p.id, "category": cat, "synth_id": p.synth_id})
        fp = hashlib.sha256(
            json.dumps(p.parameters.model_dump(), sort_keys=True).encode()
        ).hexdigest()[:16]
        if fp in fingerprints:
            duplicate_pairs += 1
        fingerprints.append(fp)

    near_dupes = 0
    for i, a in enumerate(presets):
        for b in presets[i + 1 :]:
            if a.parameters.category != b.parameters.category:
                continue
            sim = SynthParameters.cosine_similarity(
                a.parameters.to_timbre_vector(),
                b.parameters.to_timbre_vector(),
            )
            if _quantize_fingerprint(a.parameters) == _quantize_fingerprint(b.parameters):
                near_dupes += 1

    targets = {f"{s}:{c}": n for s, c, n in UNDERGROUND_SLOTS}
    achieved = {f"{s}:{c}": 0 for s, c, _ in UNDERGROUND_SLOTS}
    for p in presets:
        key = f"{p.synth_id}:{p.parameters.category}"
        if key in achieved:
            achieved[key] += 1

    missing_slots = [k for k, n in targets.items() if achieved.get(k, 0) < n]

    return {
        "preset_count": len(presets),
        "counts_by_category": counts,
        "counts_by_synth": by_synth,
        "exact_duplicate_hashes": duplicate_pairs,
        "near_duplicate_pairs_same_category": near_dupes,
        "parameter_range_violations": len(range_violations),
        "range_violation_samples": range_violations[:8],
        "target_slots": targets,
        "achieved_slots": achieved,
        "missing_slots": missing_slots,
        "ok": not missing_slots and duplicate_pairs == 0 and not range_violations and near_dupes == 0,
    }


def bank_document(presets: list[Preset], *, seed: int, build_ms: float) -> dict[str, Any]:
    audit = audit_underground_bank(presets)
    return {
        "version": FACTORY_BANK_VERSION,
        "schema": "synth_forge_underground_v1",
        "seed": seed,
        "build_ms": round(build_ms, 2),
        "targetQuotas": {f"{s}/{c}": n for s, c, n in UNDERGROUND_SLOTS},
        "achievedQuotas": audit["achieved_slots"],
        "audit": audit,
        "presets": [
            {
                "id": p.id,
                "name": p.name,
                "synth_id": p.synth_id,
                "category": p.parameters.category,
                "parameters": p.parameters.model_dump(),
            }
            for p in presets
        ],
    }


def load_bank(path: Path | None = None) -> dict[str, Any]:
    path = path or DEFAULT_BANK_PATH
    return json.loads(path.read_text(encoding="utf-8"))


def presets_from_document(doc: dict[str, Any]) -> list[Preset]:
    out: list[Preset] = []
    for row in doc.get("presets", []):
        out.append(
            Preset(
                id=row["id"],
                name=row["name"],
                synth_id=row["synth_id"],
                parameters=SynthParameters.model_validate(row["parameters"]),
            )
        )
    return out


def write_bank_file(path: Path | None = None, *, seed: int = 20261214) -> dict[str, Any]:
    path = path or DEFAULT_BANK_PATH
    t0 = time.perf_counter()
    presets = build_underground_bank(seed=seed)
    doc = bank_document(presets, seed=seed, build_ms=(time.perf_counter() - t0) * 1000)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(doc, indent=2), encoding="utf-8")
    return doc