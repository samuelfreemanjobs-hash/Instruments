#!/usr/bin/env bash
# Measure MemphisPhonkFactory (DiskLordz Drum Factory VST engine) and refresh artifacts.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
VST="${ROOT}/vst/MemphisPhonkFactory"
BUILD="${VST}/build"
ART="${ROOT}/docs/elite-pass/DrumFactory"
MEASURE="${BUILD}/MemphisPhonkEliteMeasure_artefacts/Release/MemphisPhonkEliteMeasure"

if [[ ! -x "${MEASURE}" ]]; then
  echo "Build MemphisPhonkEliteMeasure first (see vst/MemphisPhonkFactory/README.md)." >&2
  exit 1
fi

mkdir -p "${ART}/wav_after" "${ART}/wav_before"
"${MEASURE}" --json "${ART}/metrics_after_raw.json" --out-dir "${ART}/wav_after" >/dev/null

python3 "${ART}/plot_spectra.py" \
  --before "${ART}/wav_before" \
  --after "${ART}/wav_after" \
  --voice kick \
  --out "${ART}/spectrum_kick_before_after.png"

python3 "${ART}/plot_spectra.py" \
  --before "${ART}/wav_before" \
  --after "${ART}/wav_after" \
  --voice hat \
  --out "${ART}/spectrum_hat_before_after.png"

echo "Updated ${ART}"