#!/usr/bin/env python3
"""Offline render + spectral metrics for NTS-1 mkII bass oscillators (host gcc build)."""
from __future__ import annotations

import json
import re
import subprocess
import sys
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[2]
SDK = REPO / ".deps" / "logue-sdk"
HOST_DIR = REPO / "tools" / "mkii" / "host"
COMMON_INC = REPO / "src" / "mkii" / "common"
OSC_ROOT = REPO / "src" / "mkii" / "oscillators"

BASS_SLUGS = [
    "tr808_kick_phonk",
    "west_coast_moog_funk",
    "juno_106_rnb_bass",
    "dilla_type_bass",
    "moog_sub_phatty_bass",
    "prophet5_funk_rnb_bass",
    "dx7_lately_bass",
    "sh101_babyface_bass",
    "moog_voyager_se1_squelch",
    "cardo_got_wings_gfunk",
    "larry_june_bay_cruise_bass",
    "khalifa_haze_stoner_bass",
    "juicy_j_three6_memphis_bass",
    "ensoniq_eps1_memphis_bass",
]

NOTES = (36, 48, 60, 72, 84)
FS = 48000.0
RENDER_SEC = 1.25

HEADER_INIT_RE = re.compile(
    r"\{0,\s*1023,\s*0,\s*(\d+),", re.MULTILINE
)


def parse_header_inits(slug: str) -> list[int]:
    header = OSC_ROOT / slug / "header.c"
    text = header.read_text(encoding="utf-8")
    inits = [int(m.group(1)) for m in HEADER_INIT_RE.finditer(text)]
    num = 0
    for line in text.splitlines():
        if ".num_params" in line:
            num = int(line.split("=")[1].strip().rstrip(","))
            break
    while len(inits) < num:
        inits.append(512)
    return inits[:num]


def stress_params(inits: list[int]) -> list[int]:
    """Open filter / max bright oscillators for alias stress."""
    out = list(inits)
    if len(out) > 0:
        out[0] = 0  # VIBE bright
    if len(out) > 1:
        out[1] = 1023  # saw / primary osc
    if len(out) > 2:
        out[2] = 1023
    return out


def compile_measure(slug: str) -> Path:
    unit_dir = OSC_ROOT / slug
    out_bin = HOST_DIR / f"measure_{slug}"
    sdk_common = SDK / "platform" / "nts-1_mkii" / "common"
    stubs = HOST_DIR / "stubs"
    cmd = [
        "g++-12",
        "-O2",
        "-std=c++17",
        "-Wall",
        "-Wextra",
        f"-I{stubs}",
        f"-I{unit_dir}",
        f"-I{COMMON_INC}",
        f"-I{sdk_common}",
        str(HOST_DIR / "measure_unit.cpp"),
        "-lm",
        "-o",
        str(out_bin),
    ]
    subprocess.run(cmd, check=True, cwd=REPO)
    return out_bin


def load_pcm(path: Path) -> np.ndarray:
    return np.fromfile(path, dtype=np.float32)


def alias_inharmonic_db(x: np.ndarray, f0: float) -> float:
    n = 1 << 15
    start = int(0.35 * len(x))
    seg = x[start : start + n] if len(x) >= start + n else x[start:]
    if len(seg) < 1024:
        seg = np.pad(seg, (0, 1024 - len(seg)))
    w = np.hanning(len(seg))
    spec = np.fft.rfft(seg * w)
    mag2 = (np.abs(spec) ** 2).astype(np.float64)
    freqs = np.fft.rfftfreq(len(seg), 1.0 / FS)
    harm_e = 0.0
    alias_e = 0.0
    for i, f in enumerate(freqs):
        if f < 30.0:
            continue
        if f > FS * 0.48:
            continue
        ratio = f / f0
        nearest = round(ratio)
        in_harm = nearest >= 1 and abs(ratio - nearest) < 0.04
        if in_harm:
            harm_e += mag2[i]
        else:
            alias_e += mag2[i]
    if harm_e < 1e-20:
        return 0.0
    return float(10.0 * np.log10(max(alias_e, 1e-20) / harm_e))


def midi_to_hz(note: int) -> float:
    return 440.0 * (2.0 ** ((note - 69) / 12.0))


def write_wav(path: Path, mono: np.ndarray) -> None:
    import struct
    import wave

    peak = float(np.max(np.abs(mono)))
    ceiling = 10 ** (-0.5 / 20.0)
    if peak > 1e-9:
        mono = mono * min(1.0, ceiling / peak)
    pcm = (mono * 32767.0).astype(np.int16)
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(int(FS))
        wf.writeframes(struct.pack(f"<{len(pcm)}h", *pcm))


def render_slug(slug: str, evidence_dir: Path, stress: bool) -> dict:
    inits = stress_params(parse_header_inits(slug)) if stress else parse_header_inits(slug)
    binary = compile_measure(slug)
    pcm_dir = evidence_dir / slug
    pcm_dir.mkdir(parents=True, exist_ok=True)
    rows = []
    cpu_vals = []
    for note in NOTES:
        pcm_path = pcm_dir / f"note_{note}.pcm"
        cmd = [str(binary), str(note), str(RENDER_SEC), str(pcm_path)] + [str(v) for v in inits]
        meta = {}
        for _attempt in range(3):
            proc = subprocess.run(cmd, check=True, capture_output=True, text=True)
            meta = json.loads(proc.stdout.strip().splitlines()[-1])
            x_check = load_pcm(pcm_path)
            if float(meta.get("peak", 0.0)) > 0.05 and float(np.max(np.abs(x_check))) > 0.05:
                break
        x = load_pcm(pcm_path)
        f0 = midi_to_hz(note)
        alias_db = alias_inharmonic_db(x, f0)
        wav_path = pcm_dir / f"note_{note}.wav"
        write_wav(wav_path, x)
        row = {
            "note": note,
            "hz": f0,
            "dc": meta["dc"],
            "alias_inharmonic_db": alias_db,
            "cpu_ns_per_sample": meta["cpu_ns_per_sample"],
        }
        rows.append(row)
        cpu_vals.append(meta["cpu_ns_per_sample"])
    worst = max(rows, key=lambda r: r["alias_inharmonic_db"])
    return {
        "slug": slug,
        "stress_params": stress,
        "params_10bit": inits,
        "notes": rows,
        "worst_alias_db": worst["alias_inharmonic_db"],
        "worst_note": worst["note"],
        "cpu_ns_per_sample_max": max(cpu_vals),
        "cpu_ns_per_sample_mean": sum(cpu_vals) / len(cpu_vals),
    }


def main() -> int:
    if not SDK.is_dir():
        print("Run: ./tools/mkii-automate.sh bootstrap", file=sys.stderr)
        return 1
    label = sys.argv[1] if len(sys.argv) > 1 else "before"
    slug_filter = [s for s in sys.argv[2:] if s in BASS_SLUGS] if len(sys.argv) > 2 else None
    slugs = slug_filter if slug_filter else BASS_SLUGS
    evidence = REPO / "docs" / "nts1-mkii" / "evidence" / "elite-pass" / label
    report = []
    for slug in slugs:
        print(f"== measure {slug}")
        report.append(render_slug(slug, evidence, stress=True))
    report.sort(key=lambda r: r["worst_alias_db"], reverse=True)
    summary_path = evidence / "summary.json"
    summary_path.parent.mkdir(parents=True, exist_ok=True)
    summary_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report[0], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())