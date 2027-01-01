#!/usr/bin/env bash
# Run VoyagerEliteMetrics at 44.1 / 48 / 96 kHz and merge into one JSON snapshot.
set -euo pipefail
REPO_ROOT="$(cd "$(dirname "$0")/../../../../" && pwd)"
PF="$REPO_ROOT/plugin-factory"
METRICS="$PF/build/plugins/moog-voyager/VoyagerEliteMetrics"
OUT_DIR="${1:-$REPO_ROOT/docs/elite-pass/VVoyager}"
LABEL="${2:-snapshot}"

if [[ ! -x "$METRICS" ]]; then
  echo "Missing $METRICS — build VoyagerEliteMetrics first." >&2
  exit 1
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

python3 - "$OUT_DIR" "$LABEL" "$METRICS" "$TMP" <<'PY'
import json
import subprocess
import sys
from pathlib import Path

out_dir = Path(sys.argv[1])
label = sys.argv[2]
metrics = sys.argv[3]
tmp = Path(sys.argv[4])
rates = [44100, 48000, 96000]
merged = {"label": label, "ratesHz": rates, "byRate": {}}
for sr in rates:
    out_sub = tmp / f"out_{sr}"
    out_sub.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([metrics, str(out_sub), str(sr)], capture_output=True, text=True, check=True)
    merged["byRate"][str(sr)] = json.loads(r.stdout)
    demo = out_sub / "demo_saw.wav"
    if demo.is_file():
        dest = out_dir / f"demo_saw_{label}_{sr}Hz.wav"
        dest.write_bytes(demo.read_bytes())
out_path = out_dir / f"metrics_{label}.json"
out_path.write_text(json.dumps(merged, indent=2) + "\n")
print(f"Wrote {out_path}")
PY