#!/bin/bash
# Run one real-input motion replay. This is intentionally not a GPU/frame benchmark.
# Usage:
#   MOTION_FILM=1 Tools/motion_review/run_mac.sh [old-presentation-review-dir]
#   MOTION_CAPTURE=1 Tools/motion_review/run_mac.sh [old-presentation-review-dir]
# Optional final-capture resolution:
#   MOTION_RES_X=960 MOTION_RES_Y=540
# The optional argument must contain the legacy motion.csv from
# Ashen.Presentation.MotionAndCourt (Saved/Presentation/review-*).
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
engine="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
editor="$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
resx="${MOTION_RES_X:-1280}"
resy="${MOTION_RES_Y:-720}"
baseline="${1:-}"
mkdir -p "$root/Saved/MotionReview"
out="$(mktemp -d "$root/Saved/MotionReview/replay-XXXXXXXX")"
mkdir -p "$out/profile"
echo "Motion replay: $out"

capture_arg=()
if [[ "${MOTION_CAPTURE:-0}" == "1" ]]; then
    capture_arg+=(-AshMotionCapture)
fi
if [[ "${MOTION_FILM:-0}" == "1" ]]; then
    capture_arg+=(-AshMotionFilm)
fi

"$editor" "$root/AshenWatch.uproject" \
    -windowed "-ResX=$resx" "-ResY=$resy" -UseFixedTimeStep -FPS=30 \
    -nosound -unattended -NoLiveCoding -NoAssetRegistryCacheWrite -NoSourceControl \
    -AshIsolatedTest "-AshProfile=$out/profile" "-AshMotionReplay=$out" \
    "${capture_arg[@]}" \
    -ExecCmds='Automation RunTests Ashen.Presentation.MotionReplay' \
    -TestExit='Automation Test Queue Empty' \
    "-ReportExportPath=$out" "-abslog=$out/editor.log"

python3 - "$out" <<'PY'
import json,sys
from pathlib import Path
out=Path(sys.argv[1])
report=json.loads((out/'index.json').read_text(encoding='utf-8-sig'))
assert report.get('tests'), report
failed=[t for t in report['tests'] if t.get('state')!='Success']
assert not failed, failed
assert (out/'motion_review.csv').is_file(), 'motion_review.csv missing'
print('Automation report PASS:', out)
PY

args=(--after "$out")
if [[ -n "$baseline" ]]; then
    args+=(--before-replay "$baseline")
fi
python3 "$root/Tools/motion_review/analyze_motion.py" "${args[@]}"
