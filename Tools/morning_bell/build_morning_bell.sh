#!/bin/bash
# Rebuild the standalone morning-bell source art and import it into the project.
# This script does not package, cook, or save a level.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BLENDER="${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}"
UE_ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
UE_CMD="$UE_ENGINE/Binaries/Mac/UnrealEditor-Cmd"
PROJECT="$ROOT/AshenWatch.uproject"

if [[ ! -x "$BLENDER" ]]; then
  echo "Blender not found at $BLENDER" >&2
  exit 1
fi
if [[ ! -x "$UE_CMD" ]]; then
  echo "UnrealEditor-Cmd not found at $UE_CMD" >&2
  exit 1
fi

"$BLENDER" -b --python "$ROOT/Tools/morning_bell/build_model.py"
python3 "$ROOT/Tools/morning_bell/make_corrosion_texture.py"
"$UE_CMD" "$PROJECT" \
  -run=pythonscript \
  "-script=$ROOT/Tools/morning_bell/import_morning_bell.py" \
  -unattended -NullRHI -NoSourceControl \
  "-abslog=$ROOT/Saved/MorningBellImport.log"
"$UE_CMD" "$PROJECT" \
  -run=pythonscript \
  "-script=$ROOT/Tools/morning_bell/repair_materials.py" \
  -unattended -NullRHI -NoSourceControl \
  "-abslog=$ROOT/Saved/MorningBellMaterialRepair.log"
"$UE_CMD" "$PROJECT" \
  -run=pythonscript \
  "-script=$ROOT/Tools/morning_bell/verify_materials.py" \
  -unattended -NullRHI -NoSourceControl \
  "-abslog=$ROOT/Saved/MorningBellMaterialVerify.log"
AW_MORNING_BELL_VERIFY=1 "$UE_CMD" "$PROJECT" \
  -run=pythonscript \
  "-script=$ROOT/Tools/morning_bell/import_morning_bell.py" \
  -unattended -NullRHI -NoSourceControl \
  "-abslog=$ROOT/Saved/MorningBellVerify.log"
echo "ASH_MORNING_BELL_BUILD_OK assets only; no package, no map save"
