"""Render audio from sequencer pattern JSON (per-track / stem export)."""

from __future__ import annotations

from bank_layout import PHONK_BANK_A
from phonk_loop_fx import LoopFxParams, apply_loop_fx, fx_dict, fx_from_prompt
from phonk_loop_render import SRC_RATE
from phonk_machine_engine import PROFILES, resolve_engine_id
from phonk_synth import render_slot, resolve_phonk_params

TRACK_STEMS = ("kick", "snare", "hat", "cowbell", "perc", "openhat")
TRACK_VOICES = (
    "kick_808",
    "snare_memphis",
    "hat_closed",
    "cowbell_low",
    "snare_rim",
    "hat_open",
)


_BANK_SLOT_VOICE = {spec.index: spec.key for spec in PHONK_BANK_A}


def _voice_for_note(track_index: int, note: int) -> str:
    slot = max(1, min(16, note - 35))
    return _BANK_SLOT_VOICE.get(slot, TRACK_VOICES[track_index])


def _step_delay_samples(step_index: int, base_step: int, swing: float) -> int:
    swing_r = max(0.0, min(1.0, (float(swing) - 50.0) / 12.0))
    if swing_r <= 0.0:
        return base_step
    if step_index % 2 == 1:
        return int(base_step * (1.0 + swing_r * 0.42))
    return int(base_step * (1.0 - swing_r * 0.42))


def _step_offset_samples(step_index: int, base_step: int, swing: float) -> int:
    offset = 0
    for si in range(step_index):
        offset += _step_delay_samples(si, base_step, swing)
    return offset


def render_pattern_stem(
    pattern: dict,
    track_index: int,
    *,
    prompt: str = "memphis phonk",
    engine_id: str | None = None,
    fx: LoopFxParams | None = None,
    variation: int = 0,
) -> tuple[list[float], dict]:
    if track_index < 0 or track_index >= len(TRACK_STEMS):
        raise ValueError("track_index out of range")
    bpm = float(pattern.get("bpm", 84))
    tracks = pattern.get("tracks") or []
    if track_index >= len(tracks):
        raise ValueError("track missing in pattern")
    tr = tracks[track_index]
    steps = tr.get("steps") or []
    steps_per_bar = 16
    total_steps = min(len(steps), steps_per_bar)
    base_step = int((60.0 / bpm) / 4 * SRC_RATE)
    swing = float(pattern.get("swing", 50))
    bar_samples = sum(_step_delay_samples(si, base_step, swing) for si in range(steps_per_bar))
    n = max(bar_samples, base_step * steps_per_bar)
    out = [0.0] * n

    engine = resolve_engine_id(prompt, engine_id)
    params = resolve_phonk_params(prompt, variation)
    voice_default = TRACK_VOICES[track_index]
    hits = 0

    for si in range(total_steps):
        cell = steps[si]
        if not cell.get("on"):
            continue
        hits += 1
        note = int(cell.get("note", tr.get("defaultNote", 36)))
        vel = max(0.05, min(1.0, int(cell.get("velocity", 100)) / 127.0))
        voice = _voice_for_note(track_index, note) if note else voice_default
        pcm = render_slot(voice, params, engine)
        offset = _step_offset_samples(si, base_step, swing)
        for i, s in enumerate(pcm):
            idx = offset + i
            if idx >= len(out):
                break
            out[idx] += s * vel

    fx_params = fx if fx is not None else fx_from_prompt(prompt)
    out = apply_loop_fx(out, fx_params, seed=params.seed)
    stem = TRACK_STEMS[track_index]
    meta = {
        "bpm": bpm,
        "bars": 1,
        "durationSec": round(len(out) / SRC_RATE, 4),
        "sampleRate": SRC_RATE,
        "hitCount": hits,
        "stem": stem,
        "trackIndex": track_index,
        "trackName": tr.get("name", stem),
        "drumEngine": engine,
        "drumEngineLabel": PROFILES.get(engine, PROFILES["hard_dirt_808"]).label,
        "fx": fx_dict(fx_params),
        "source": "sequencer_pattern",
    }
    return out, meta
