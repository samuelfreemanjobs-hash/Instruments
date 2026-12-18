#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
ART="$ROOT/docs/elite-pass/CHORDENGINE"
BUILD="$ROOT/DiskLordz-Audio/Build/Linux"
EXE="$BUILD/ChordEngine_PreviewSynthMetrics"

cmake -B "$BUILD" -S "$ROOT/DiskLordz-Audio" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_C_COMPILER=gcc-12
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics

# Before: main PreviewSynth snapshot
TMP="$ROOT/.elite-pass-tmp"
mkdir -p "$TMP"
git show main:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp >"$TMP/PreviewSynth.cpp"
git show main:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.h >"$TMP/PreviewSynth.h"
cp "$ROOT/DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp" "$TMP/PreviewSynth.branch.cpp"
cp "$ROOT/DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.h" "$TMP/PreviewSynth.branch.h"

cp "$TMP/PreviewSynth.cpp" "$ROOT/DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp"
cp "$TMP/PreviewSynth.h" "$ROOT/DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.h"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
(cd "$ART/wavs/before" && rm -f *.wav && "$EXE" export-wavs && mv demo_single_c6.wav midi84_before.wav && mv demo_trap_chord.wav trap_chord_before.wav)
"$EXE" all >"$ART/metrics_before_stdout.txt"

cp "$TMP/PreviewSynth.branch.cpp" "$ROOT/DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp"
cp "$TMP/PreviewSynth.branch.h" "$ROOT/DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.h"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
(cd "$ART/wavs/after" && rm -f *.wav && "$EXE" export-wavs && mv demo_single_c6.wav midi84_after.wav && mv demo_trap_chord.wav trap_chord_after.wav)
"$EXE" all >"$ART/metrics_after_stdout.txt"

python3 "$ART/generate_plots.py" \
  --before "$ART/wavs/before/midi84_before.wav" \
  --after "$ART/wavs/after/midi84_after.wav" \
  --out-dir "$ART/plots"

cp "$ART/wavs/after/"*.wav /opt/cursor/artifacts/ 2>/dev/null || true
cp "$ART/plots/"*.png /opt/cursor/artifacts/ 2>/dev/null || true