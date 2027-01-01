#!/usr/bin/env bash
set -euo pipefail
EVID="$(cd "$(dirname "$0")" && pwd)"
DISK_ROOT="$(cd "$EVID/../../../.." && pwd)"
REPO_ROOT="$(cd "$DISK_ROOT/.." && pwd)"
BUILD="$DISK_ROOT/Build/Linux"
BASE_BRANCH="${BASE_BRANCH:-cursor/chord-engine-elite-pass5-voicing-a679}"
PROC="$DISK_ROOT/Products/ChordEngine/Source/PluginProcessor.cpp"
HDR="$DISK_ROOT/Products/ChordEngine/Source/PluginProcessor.h"
SAVE_PROC="$(mktemp)"
SAVE_HDR="$(mktemp)"
cp "$PROC" "$SAVE_PROC"
cp "$HDR" "$SAVE_HDR"

cmake -B "$BUILD" -S "$DISK_ROOT" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_C_COMPILER=gcc-12 \
  -DCHORDENGINE_PREVIEW_RETARGET=ON \
  -DDISKLOORDZ_AUDIO_BUILD_TESTS=ON
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_VST3 ChordEngine_PreviewSynthMetrics \
  ChordEngine_VoicingRetargetMetrics

"$BUILD/ChordEngine_PreviewSynthMetrics" all-multi >"$EVID/preview_after_stdout.txt"
"$BUILD/ChordEngine_VoicingRetargetMetrics" all-multi >"$EVID/voicing_retarget_after_stdout.txt"

git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.cpp" >"$PROC"
git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.h" >"$HDR"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine ChordEngine_VoicingRetargetMetrics
"$BUILD/ChordEngine_VoicingRetargetMetrics" all-multi >"$EVID/voicing_retarget_before_stdout.txt"

mkdir -p "$EVID/wavs/before" "$EVID/wavs/after"
( cd "$EVID/wavs/after" && "$BUILD/ChordEngine_PreviewSynthMetrics" export-wavs 48000 )
(
  cd "$EVID/wavs/before"
  git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.cpp" >"$PROC"
  git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.h" >"$HDR"
  cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine ChordEngine_VoicingRetargetMetrics
  "$BUILD/ChordEngine_VoicingRetargetMetrics" export-wavs 48000
  mv demo_inversion_retarget.wav ../before/
)
cp "$SAVE_PROC" "$PROC"
cp "$SAVE_HDR" "$HDR"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine ChordEngine_VoicingRetargetMetrics
( cd "$EVID/wavs/after" && "$BUILD/ChordEngine_VoicingRetargetMetrics" export-wavs 48000 && mv demo_inversion_retarget.wav . )

rm -f "$SAVE_PROC" "$SAVE_HDR"
python3 -c "import matplotlib" 2>/dev/null || pip install matplotlib -q
python3 "$EVID/write_metrics_json.py" --evidence-dir "$EVID" --base-branch "$BASE_BRANCH"
python3 "$EVID/generate_plots.py" --evidence-dir "$EVID"