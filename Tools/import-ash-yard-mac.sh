#!/bin/bash
# Independent AshYard source export + Unreal asset import.
# This intentionally never invokes UBT and never opens or saves a map.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WEB="${1:-/Users/han/Projects/Software/JavaScript/ashen-watch}"
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
UE_CMD="$ENGINE/Binaries/Mac/UnrealEditor-Cmd"
SOURCE="$ROOT/SourceArt/ash-yard"
STAGE="$(mktemp -d "$ROOT/Saved/AshYardImport.XXXXXX")"
PROJECT="$STAGE/AshYardImport.uproject"

mkdir -p "$STAGE/Config" "$STAGE/Content/Textures" "$STAGE/Content/ThreePlayable"
cat > "$PROJECT" <<'JSON'
{
  "FileVersion": 3,
  "EngineAssociation": "5.8",
  "Category": "",
  "Description": "Temporary no-module host for independent AshYard asset import",
  "Modules": [],
  "Plugins": [
    { "Name": "PythonScriptPlugin", "Enabled": true },
    { "Name": "EditorScriptingUtilities", "Enabled": true }
  ]
}
JSON

# The material keeps references to the project's existing brown-mud scans.
# Copying them into the throwaway host only makes those package paths resolvable
# while the material graph is built; they are never copied back over the originals.
cp -R "$ROOT/Content/Textures/brown_mud_leaves_01" "$STAGE/Content/Textures/"

echo "[AshYard] 1/4 exporting current Web mud/contact geometry"
node "$ROOT/SourceArt/Tools/export_ash_yard.mjs" "$WEB" "$SOURCE"
echo "[AshYard] 2/4 generating GLB + footprint textures"
python3 "$ROOT/SourceArt/Tools/generate_ash_yard_assets.py" --dir "$SOURCE"
echo "[AshYard] 3/4 importing /Game/ThreePlayable/Yard in a no-module UE process"
ASH_YARD_SOURCE="$SOURCE" "$UE_CMD" "$PROJECT" \
  -run=pythonscript -script="$ROOT/Tools/ue/import_ash_yard.py" \
  -unattended -NullRHI -NoSound -NoSourceControl \
  -abslog="$STAGE/import.log" >"$STAGE/import.stdout" 2>&1 || {
    echo "[AshYard] import failed; inspect $STAGE/import.log" >&2
    tail -80 "$STAGE/import.log" >&2 || true
    exit 1
  }
grep -q 'ASH_YARD_IMPORT_OK' "$STAGE/import.log" || {
  echo "[AshYard] importer did not report success; inspect $STAGE/import.log" >&2
  exit 1
}

echo "[AshYard] 4/4 copying only new Yard assets into the target project"
python3 - "$STAGE/Content/ThreePlayable/Yard" "$ROOT/Content/ThreePlayable/Yard" <<'PY'
import shutil, sys
from pathlib import Path
src, dst = map(Path, sys.argv[1:3])
if not src.is_dir():
    raise SystemExit(f'missing staged assets: {src}')
dst.parent.mkdir(parents=True, exist_ok=True)
shutil.copytree(src, dst, dirs_exist_ok=True)
print(f'copied {src} -> {dst}')
PY

find "$ROOT/Content/ThreePlayable/Yard" -type f -maxdepth 4 | sort
echo "[AshYard] OK; no map or UBT was touched. Log: $STAGE/import.log"
