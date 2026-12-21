#!/usr/bin/env bash
# Capture EliteMeasure "before" metrics against PR #181 voice baseline (linear interp).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

BASE_REF="${HUCKABY_ELITE_BASE_REF:-origin/cursor/huckaby-elite-pass-sound-0e6c}"
OUT_DIR="${1:-docs/elite-pass/Huckaby}"

git fetch origin cursor/huckaby-elite-pass-sound-0e6c 2>/dev/null || true

VOICE_PATH="$ROOT/HuckabyPatternEngine/Source/DrumVoice.h"
PROC_PATH="$ROOT/HuckabyPatternEngine/Source/PluginProcessor.cpp"
VOICE_BACKUP="$(mktemp)"
PROC_BACKUP="$(mktemp)"
trap 'cp "$VOICE_BACKUP" "$VOICE_PATH"; cp "$PROC_BACKUP" "$PROC_PATH"; rm -f "$VOICE_BACKUP" "$PROC_BACKUP"' EXIT

cp "$VOICE_PATH" "$VOICE_BACKUP"
cp "$PROC_PATH" "$PROC_BACKUP"

git show "$BASE_REF:HuckabyPatternEngine/Source/DrumVoice.h" > "$VOICE_PATH"
# Parent voice has no setHostSampleRate — drop the prepareToPlay hook while measuring baseline.
sed -i '/for (auto& voice : voices)/,/voice.setHostSampleRate/d' "$PROC_PATH"

cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12 >/dev/null
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure

"$ROOT/build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure" "$OUT_DIR" before-pass2

echo "Wrote $OUT_DIR/metrics_before-pass2.json from $BASE_REF DrumVoice baseline"