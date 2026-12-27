#!/usr/bin/env bash
set -euo pipefail
EVID="$(cd "$(dirname "$0")" && pwd)"
DISK_ROOT="$(cd "$EVID/../../../.." && pwd)"
REPO_ROOT="$(cd "$DISK_ROOT/.." && pwd)"
BUILD="$DISK_ROOT/Build/Linux"
THEORY="$DISK_ROOT/DPF-MIDI/MusicTheory/MusicTheory.cpp"
PROC="$DISK_ROOT/Products/ChordEngine/Source/PluginProcessor.cpp"
BASE_BRANCH="${BASE_BRANCH:-cursor/chord-engine-elite-pass4-legato-d6ca}"
SAVE_THEORY="$(mktemp)"
SAVE_PROC="$(mktemp)"
cp "$THEORY" "$SAVE_THEORY"
cp "$PROC" "$SAVE_PROC"

cmake -B "$BUILD" -S "$DISK_ROOT" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=g++-12 \
  -DCMAKE_C_COMPILER=gcc-12 \
  -DCHORDENGINE_PREVIEW_RETARGET=ON
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_VoicingMetrics ChordEngine_PreviewSynthMetrics

TMP="$DISK_ROOT/.elite-pass5-tmp"
mkdir -p "$TMP"
git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/DPF-MIDI/MusicTheory/MusicTheory.cpp" >"$TMP/MusicTheory.before.cpp"

g++-12 -std=c++17 -O2 -I"$DISK_ROOT" -I"$DISK_ROOT/DPF-MIDI/MusicTheory" \
  "$DISK_ROOT/Tests/VoicingMetrics/voicing_before_only.cpp" \
  "$TMP/MusicTheory.before.cpp" \
  "$DISK_ROOT/Products/ChordEngine/Source/ProgressionLibrary.cpp" \
  -o "$TMP/voicing_before"
"$TMP/voicing_before" >"$EVID/metrics_before_stdout.txt"

"$BUILD/ChordEngine_VoicingMetrics" >"$EVID/metrics_after_stdout.txt"
"$BUILD/ChordEngine_PreviewSynthMetrics" all >"$EVID/preview_synth_metrics_stdout.txt"

mkdir -p "$EVID/wavs/before" "$EVID/wavs/after"

git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/DPF-MIDI/MusicTheory/MusicTheory.cpp" >"$THEORY"
git -C "$REPO_ROOT" show "${BASE_BRANCH}:DiskLordz-Audio/Products/ChordEngine/Source/PluginProcessor.cpp" >"$PROC"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
( cd "$EVID/wavs/before" && "$BUILD/ChordEngine_PreviewSynthMetrics" export-wavs )

cp "$SAVE_THEORY" "$THEORY"
cp "$SAVE_PROC" "$PROC"
cmake --build "$BUILD" -j"$(nproc)" --target ChordEngine_PreviewSynthMetrics
( cd "$EVID/wavs/after" && "$BUILD/ChordEngine_PreviewSynthMetrics" export-wavs )

rm -f "$SAVE_THEORY" "$SAVE_PROC"

python3 -c "import matplotlib" 2>/dev/null || pip install matplotlib -q
python3 "$EVID/write_metrics_json.py" --evidence-dir "$EVID" --base-branch "$BASE_BRANCH"
python3 "$EVID/generate_plots.py" --evidence-dir "$EVID"