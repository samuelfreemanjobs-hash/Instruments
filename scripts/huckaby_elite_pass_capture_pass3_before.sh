#!/usr/bin/env bash
# Capture EliteMeasure "before-pass4" against PR #235 (pass #3) DrumVoice — no FIR priming.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

BASE_REF="${HUCKABY_ELITE_BASE_REF:-origin/cursor/huckaby-elite-pass-3-voice-steal-43a3}"
OUT_DIR="${1:-docs/elite-pass/Huckaby}"

git fetch origin cursor/huckaby-elite-pass-3-voice-steal-43a3 2>/dev/null || true

VOICE_PATH="$ROOT/HuckabyPatternEngine/Source/DrumVoice.h"
LIB_PATH="$ROOT/HuckabyPatternEngine/Source/MidiPatternLibrary.cpp"
MEASURE_PATH="$ROOT/HuckabyPatternEngine/Tests/EliteMeasure.cpp"
VOICE_BACKUP="$(mktemp)"
LIB_BACKUP="$(mktemp)"
MEASURE_BACKUP="$(mktemp)"
trap 'cp "$VOICE_BACKUP" "$VOICE_PATH"; cp "$LIB_BACKUP" "$LIB_PATH"; cp "$MEASURE_BACKUP" "$MEASURE_PATH"; rm -f "$VOICE_BACKUP" "$LIB_BACKUP" "$MEASURE_BACKUP"' EXIT

cp "$VOICE_PATH" "$VOICE_BACKUP"
cp "$LIB_PATH" "$LIB_BACKUP"
cp "$MEASURE_PATH" "$MEASURE_BACKUP"

git show "$BASE_REF:HuckabyPatternEngine/Source/DrumVoice.h" >"$VOICE_PATH"
# Keep pass #4 harness (hat-roll metric) but run against pass #3 voice / factory count on base.

cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure

"$ROOT/build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure" "$OUT_DIR" before-pass4

echo "Wrote $OUT_DIR/metrics_before-pass4.json from $BASE_REF voice baseline"
echo "Rebuild EliteMeasure against pass #4 sources, then run post-pass4:"
echo "  cmake --build build -j --target HuckabyPatternEngine_EliteMeasure"
echo "  ./build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure $OUT_DIR post-pass4"