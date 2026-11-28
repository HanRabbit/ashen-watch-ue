#!/bin/bash
# Generate only /Game/ThreePlayable/Scene/Materials.
# This never invokes UBT, opens a map for editing, or saves ThreeOriginal/Blockout.
set -eu

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
CMD="$ENGINE/Binaries/Mac/UnrealEditor-Cmd"
PROJ="$ROOT/AshenWatch.uproject"
SCRIPT="$ROOT/Tools/ue/build_three_playable_scene_surfaces.py"
OUT="$(mktemp -d "$ROOT/Saved/ThreePlayableSurfaces.XXXXXX")"
LOG="$OUT/build.log"
STDOUT="$OUT/stdout.log"

if [ ! -x "$CMD" ]; then
  echo "[SceneSurfaces] UnrealEditor-Cmd not found: $CMD" >&2
  exit 1
fi
if [ ! -f "$SCRIPT" ]; then
  echo "[SceneSurfaces] Missing generator: $SCRIPT" >&2
  exit 1
fi

for glb in \
  "$ROOT/SourceArt/three/architecture.glb" \
  "$ROOT/SourceArt/three/floors.glb" \
  "$ROOT/SourceArt/three/landmarks.glb" \
  "$ROOT/SourceArt/three/well.glb" \
  "$ROOT/SourceArt/three/doors/Doors.glb"; do
  if [ ! -f "$glb" ]; then
    echo "[SceneSurfaces] Missing source GLB: $glb" >&2
    exit 1
  fi
done

echo "[SceneSurfaces] Generating /Game/ThreePlayable/Scene/Materials"
echo "[SceneSurfaces] Log: $LOG"

"$CMD" "$PROJ" \
  -run=pythonscript \
  "-script=$SCRIPT" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding -NoAssetRegistryCacheWrite \
  "-abslog=$LOG" >"$STDOUT" 2>&1 || {
    echo "[SceneSurfaces] Material generation failed." >&2
    tail -100 "$LOG" >&2 || tail -100 "$STDOUT" >&2 || true
    exit 1
  }

if ! grep -q 'ASH_SCENE_SURFACE_OK' "$LOG"; then
  echo "[SceneSurfaces] Generator did not report success; inspect $LOG" >&2
  tail -100 "$LOG" >&2 || true
  exit 1
fi

grep -E 'ASH_SCENE_SURFACE_(UV0|SLOTS|MASTER|INSTANCE|OK)' "$LOG" | tail -80 || true
echo "[SceneSurfaces] OK. No map or ThreeOriginal asset was saved."
