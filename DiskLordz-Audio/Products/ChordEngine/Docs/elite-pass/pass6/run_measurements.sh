#!/usr/bin/env bash
set -euo pipefail
EVID="$(cd "$(dirname "$0")" && pwd)"
DISK_ROOT="$(cd "$EVID/../../../../.." && pwd)"
REPO_ROOT="$(cd "$DISK_ROOT/.." && pwd)"
BUILD="$DISK_ROOT/Build/Linux"
PREVIEW="$DISK_ROOT/Products/ChordEngine/Source/PreviewSynth.cpp"
BASE_BRANCH="${BASE_BRANCH:-cursor/chord-engine-elite-pass5-voicing-a679}"
SAVE_PREVIEW="$(mktemp)"
cp "$PREVIEW" "$SAVE_PREVIEW"

cmake -B "$BUILD" -S "$DISK_ROOT" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_C_COMPILER=gcc-12 \
  -DCHORDENGINE_PREVIEW_RETARGET=ON
cmake --build "$BUILD" -j"$(nproc)" \
  --target ChordEngine_PreviewSynthMetrics ChordEngine_PreviewSynthRetargetContractTests

"$BUILD/ChordEngine_PreviewSynthMetrics" all-multi-sr >"$EVID/metrics_after_stdout.txt"
mkdir -p "$EVID/wavs/after"
( cd "$EVID/wavs/after" && "$BUILD/ChordEngine_PreviewSynthMetrics" export-wavs 48000 )

git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PreviewSynth.cpp" >"$PREVIEW"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
"$BUILD/ChordEngine_PreviewSynthMetrics" all-multi-sr >"$EVID/metrics_before_stdout.txt"
mkdir -p "$EVID/wavs/before"
( cd "$EVID/wavs/before" && "$BUILD/ChordEngine_PreviewSynthMetrics" export-wavs 48000 )

cp "$SAVE_PREVIEW" "$PREVIEW"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics

rm -f "$SAVE_PREVIEW"
python3 -c "import matplotlib" 2>/dev/null || pip install matplotlib -q
python3 "$EVID/write_metrics_json.py" --evidence-dir "$EVID" --base-branch "$BASE_BRANCH"
python3 "$EVID/generate_plots.py" --evidence-dir "$EVID"