#!/bin/bash
# Standalone import wrapper. It never builds, opens, saves, or plays a map.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
CMD="$ENGINE/Binaries/Mac/UnrealEditor-Cmd"
PROJECT="$ROOT/AshenWatch.uproject"
SOURCE="$ROOT/SourceArt/cinematic_hero/Well.glb"
IMPORT="$HERE/import_cinematic_hero_well.py"
INSPECT="$HERE/inspect_well_glb.py"
LOG_DIR="$(mktemp -d "$HERE/import-log.XXXXXX")"
LOG="$LOG_DIR/import.log"
STDOUT="$LOG_DIR/stdout.log"

python3 "$INSPECT" \
  --target "$SOURCE" \
  --reference "$ROOT/SourceArt/three/well.glb" \
  --json "$HERE/well_inspection.json" --summary-only > "$HERE/well_inspection.txt"

if [ ! -f "$SOURCE" ]; then
  echo "[CinematicHero] Missing source GLB: $SOURCE"
  echo "[CinematicHero] Safe fallback active: legacy Three_well remains untouched."
  exit 0
fi

if [ ! -x "$CMD" ]; then
  echo "[CinematicHero] UnrealEditor-Cmd not found: $CMD" >&2
  exit 1
fi
if [ ! -f "$PROJECT" ] || [ ! -f "$IMPORT" ]; then
  echo "[CinematicHero] Missing project or importer; source GLB was not imported." >&2
  exit 1
fi

echo "[CinematicHero] Importing $SOURCE"
echo "[CinematicHero] Log: $LOG"

set +e
"$CMD" "$PROJECT" \
  -run=pythonscript \
  "-script=$IMPORT" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding -NoAssetRegistryCacheWrite \
  "-abslog=$LOG" >"$STDOUT" 2>&1
STATUS=$?
set -e

if [ "$STATUS" -ne 0 ]; then
  echo "[CinematicHero] Import failed; legacy well remains the safe fallback." >&2
  tail -120 "$LOG" >&2 || tail -120 "$STDOUT" >&2 || true
  echo "[CinematicHero] Full log: $LOG" >&2
  exit "$STATUS"
fi

if ! grep -q 'ASH_CINEMATIC_HERO_IMPORT_OK' "$LOG"; then
  echo "[CinematicHero] Import process exited but did not report success." >&2
  tail -120 "$LOG" >&2 || tail -120 "$STDOUT" >&2 || true
  exit 1
fi

grep -E 'ASH_CINEMATIC_HERO_(IMPORTED|IMPORT_OK|REPORT)' "$LOG" | tail -40 || true
echo "[CinematicHero] OK. /Game/ThreePlayable/CinematicHero is cook-visible; no map was changed."
