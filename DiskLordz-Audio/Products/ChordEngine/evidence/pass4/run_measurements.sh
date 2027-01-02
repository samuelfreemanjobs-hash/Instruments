#!/usr/bin/env bash
set -euo pipefail
EVID="$(cd "$(dirname "$0")" && pwd)"
DISK_ROOT="$(cd "$EVID/../../../.." && pwd)"
REPO_ROOT="$(cd "$DISK_ROOT/.." && pwd)"
BUILD="$DISK_ROOT/Build/Linux"
EXE="$BUILD/ChordEngine_PreviewSynthMetrics"
SRC="$DISK_ROOT/Products/ChordEngine/Source"
PROC_SRC="$DISK_ROOT/Products/ChordEngine/Source/PluginProcessor.cpp"
BASE_BRANCH="${BASE_BRANCH:-cursor/chord-engine-elite-pass3-tone-5f9b}"
METRICS="$DISK_ROOT/Tests/PreviewSynthMetrics/PreviewSynthMetrics.cpp"

cmake -B "$BUILD" -S "$DISK_ROOT" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_C_COMPILER=gcc-12 \
  -DCHORDENGINE_PREVIEW_RETARGET=OFF
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics

TMP="$DISK_ROOT/.elite-pass4-tmp"
mkdir -p "$TMP"
AFTER_REF="${AFTER_REF:-HEAD}"
save_after_artifacts() {
  git -C "$REPO_ROOT" show "${AFTER_REF}:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp" \
    >"$TMP/PreviewSynth.after.cpp"
  git -C "$REPO_ROOT" show "${AFTER_REF}:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.h" \
    >"$TMP/PreviewSynth.after.h"
  git -C "$REPO_ROOT" show "${AFTER_REF}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.cpp" \
    >"$TMP/PluginProcessor.after.cpp"
  git -C "$REPO_ROOT" show "${AFTER_REF}:DiskLordz-Audio/Tests/PreviewSynthMetrics/PreviewSynthMetrics.cpp" \
    >"$TMP/PreviewSynthMetrics.after.cpp"
}
save_after_artifacts

git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp" \
  >"$SRC/PreviewSynth.cpp"
git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.h" \
  >"$SRC/PreviewSynth.h"
git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.cpp" \
  >"$PROC_SRC"

cmake -B "$BUILD" -S "$DISK_ROOT" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCHORDENGINE_PREVIEW_RETARGET=OFF
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
"$EXE" all >"$EVID/metrics_before_stdout.txt"
mkdir -p "$EVID/wavs/before"
( cd "$EVID/wavs/before" && "$EXE" export-wavs )

cp "$TMP/PreviewSynth.after.cpp" "$SRC/PreviewSynth.cpp"
cp "$TMP/PreviewSynth.after.h" "$SRC/PreviewSynth.h"
cp "$TMP/PluginProcessor.after.cpp" "$PROC_SRC"
cp "$TMP/PreviewSynthMetrics.after.cpp" "$METRICS"

cmake -B "$BUILD" -S "$DISK_ROOT" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCHORDENGINE_PREVIEW_RETARGET=ON
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
"$EXE" all >"$EVID/metrics_after_stdout.txt"
mkdir -p "$EVID/wavs/after"
( cd "$EVID/wavs/after" && "$EXE" export-wavs )

python3 -c "import matplotlib" 2>/dev/null || pip install matplotlib -q
python3 "$EVID/generate_plots.py" --evidence-dir "$EVID"
python3 "$EVID/write_metrics_json.py" --evidence-dir "$EVID" --base-branch "$BASE_BRANCH"