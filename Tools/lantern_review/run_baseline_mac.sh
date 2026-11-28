#!/bin/bash
# Run the narrow real-input lantern grip fixture in the current tree or a
# fixed baseline clone. This script launches one UE editor instance; it does
# not build the project and does not touch any other fixture.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
engine="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
editor="$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
mkdir -p "$root/Saved/LanternReview"
out="$(mktemp -d "$root/Saved/LanternReview/lantern-XXXXXXXX")"
mkdir -p "$out/profile"
echo "Lantern review: $out"

portrait=()
if [[ "${LANTERN_FRONT:-0}" == 1 ]]; then portrait+=(-AshLanternFront); fi
"$editor" "$root/AshenWatch.uproject" ${portrait[@]+"${portrait[@]}"} \
    -windowed -ForceRes -ResX=1280 -ResY=720 -UseFixedTimeStep -FPS=30 \
    -nosound -unattended -NoLiveCoding -NoAssetRegistryCacheWrite -NoSourceControl \
    -AshIsolatedTest "-AshProfile=$out/profile" "-AshLanternReview=$out" \
    -ExecCmds='Automation RunTests Ashen.Presentation.LanternGrip' \
    -TestExit='Automation Test Queue Empty' \
    "-ReportExportPath=$out" "-abslog=$out/editor.log"

python3 - "$out" <<'PY'
import json
import sys
from pathlib import Path

out = Path(sys.argv[1])
report_path = out / "index.json"
if not report_path.is_file():
    raise SystemExit(f"Automation report missing: {report_path}")
report = json.loads(report_path.read_text(encoding="utf-8-sig"))
tests = report.get("tests") or []
failed = [test for test in tests if test.get("state") != "Success"]
if failed:
    print(json.dumps(failed, ensure_ascii=False, indent=2))
    raise SystemExit("Automation report FAILED")
print("Automation report PASS:", out)
PY

analysis_status=0
if [[ -f "$out/lantern_review.csv" ]]; then
    python3 "$root/Tools/lantern_review/analyze_lantern.py" \
        --input "$out" \
        --output "$out/lantern_analysis.json" || analysis_status=$?
else
    echo "lantern_review.csv missing" >&2
    analysis_status=1
fi

echo "Artifacts:"
echo "  $out/lantern_review.csv"
echo "  $out/stills/"
echo "  $out/lantern_analysis.json"
if [[ "$analysis_status" -ne 0 ]]; then
    echo "Lantern quality checks failed; inspect lantern_analysis.json." >&2
    exit "$analysis_status"
fi
