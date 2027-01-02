#!/usr/bin/env bash
# Capture EliteMeasure "before-pass3" metrics against PR #217 voice-steal baseline (hard retrigger on slot 0).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

BASE_REF="${HUCKABY_ELITE_BASE_REF:-origin/cursor/huckaby-elite-pass-2-sound-86aa}"
OUT_DIR="${1:-docs/elite-pass/Huckaby}"

git fetch origin cursor/huckaby-elite-pass-2-sound-86aa 2>/dev/null || true

VOICE_PATH="$ROOT/HuckabyPatternEngine/Source/DrumVoice.h"
PROC_CPP="$ROOT/HuckabyPatternEngine/Source/PluginProcessor.cpp"
PROC_H="$ROOT/HuckabyPatternEngine/Source/PluginProcessor.h"
VOICE_BACKUP="$(mktemp)"
PROC_CPP_BACKUP="$(mktemp)"
PROC_H_BACKUP="$(mktemp)"
trap 'cp "$VOICE_BACKUP" "$VOICE_PATH"; cp "$PROC_CPP_BACKUP" "$PROC_CPP"; cp "$PROC_H_BACKUP" "$PROC_H"; rm -f "$VOICE_BACKUP" "$PROC_CPP_BACKUP" "$PROC_H_BACKUP"' EXIT

cp "$VOICE_PATH" "$VOICE_BACKUP"
cp "$PROC_CPP" "$PROC_CPP_BACKUP"
cp "$PROC_H" "$PROC_H_BACKUP"

git show "$BASE_REF:HuckabyPatternEngine/Source/DrumVoice.h" >"$VOICE_PATH"
git show "$BASE_REF:HuckabyPatternEngine/Source/PluginProcessor.cpp" >"$PROC_CPP"

# Keep measurement accessors; drop pass #3 voice-generation / allocateVoiceAt if absent on base.
python3 - <<'PY'
from pathlib import Path
cpp = Path("HuckabyPatternEngine/Source/PluginProcessor.cpp")
text = cpp.read_text()
if "allocateVoiceAt" not in text and "findFreeVoiceIndex" in text:
    text = text.replace(
        "    const int voiceIdx = findFreeVoiceIndex();\n    voices[static_cast<size_t>(voiceIdx)].trigger(std::move(sample), v);",
        "    const int voiceIdx = findFreeVoiceIndex();\n    voices[static_cast<size_t>(voiceIdx)].trigger(std::move(sample), v);",
    )
cpp.write_text(text)
PY

# Inject harness accessors from current branch when base lacks them.
if ! grep -q getVoiceForTest "$PROC_CPP"; then
  python3 - <<'PY'
from pathlib import Path
path = Path("HuckabyPatternEngine/Source/PluginProcessor.cpp")
text = path.read_text()
needle = "} // namespace huckaby"
block = """
DrumVoice& HuckabyAudioProcessor::getVoiceForTest(int voiceIndex) noexcept
{
    return voices[static_cast<size_t>(juce::jlimit(0, kMaxVoices - 1, voiceIndex))];
}

int HuckabyAudioProcessor::findVoiceSlotForTest() noexcept
{
    return findFreeVoiceIndex();
}

void HuckabyAudioProcessor::allocateVoiceForTest(int voiceIndex,
                                                std::shared_ptr<SampleData> sample,
                                                float gain) noexcept
{
    if (!juce::isPositiveAndBelow(voiceIndex, kMaxVoices))
        return;

    voices[static_cast<size_t>(voiceIndex)].trigger(std::move(sample), gain);
}

void HuckabyAudioProcessor::setSoloVoiceForTest(int voiceIndex) noexcept
{
    soloVoiceForTest = voiceIndex;
}

"""
if needle not in text:
    raise SystemExit("namespace close not found")
path.write_text(text.replace(needle, block + needle, 1))
PY
fi

if ! grep -q getVoiceForTest "$PROC_H"; then
  python3 - <<'PY'
from pathlib import Path
path = Path("HuckabyPatternEngine/Source/PluginProcessor.h")
lines = path.read_text().splitlines()
insert = [
    "    DrumVoice& getVoiceForTest(int voiceIndex) noexcept;",
    "    int findVoiceSlotForTest() noexcept;",
]
out = []
inserted = False
for line in lines:
    out.append(line)
    if not inserted and "getGlobalTickIndexForTest" in line:
        out.extend(insert)
        out.append("    void allocateVoiceForTest(int voiceIndex, std::shared_ptr<SampleData> sample, float gain = 0.85f) noexcept;")
        out.append("    void setSoloVoiceForTest(int voiceIndex) noexcept;")
        inserted = True
for idx, line in enumerate(out):
    if "std::array<DrumVoice, kMaxVoices> voices" in line:
        out.insert(idx + 1, "    int soloVoiceForTest { -1 };")
        break
path.write_text("\n".join(out) + "\n")
PY
fi

cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-12 -DCMAKE_C_COMPILER=gcc-12 >/dev/null
cmake --build build -j --target HuckabyPatternEngine_EliteMeasure

"$ROOT/build/HuckabyPatternEngine/HuckabyPatternEngine_EliteMeasure" "$OUT_DIR" before-pass3

echo "Wrote $OUT_DIR/metrics_before-pass3.json from $BASE_REF voice-steal baseline"