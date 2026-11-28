#!/bin/sh
# Standalone, no-map UE importer for the Ash mechanism assets.
#
# It launches a temporary module-free UE project whose /Game/Content is a
# symlink to this project's Content directory. This avoids loading/compiling
# the AshenWatch game module (and therefore avoids UBT) while still saving the
# imported uassets into the real /Game tree. No map is opened or saved.
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJECT=$(CDPATH= cd -- "$HERE/../.." && pwd)
UE_EDITOR=${UE_EDITOR:-"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd"}
TMP_ROOT="$PROJECT/Saved/MechanismImportProject"
UPROJECT="$TMP_ROOT/AshMechanismImport.uproject"

if [ ! -x "$UE_EDITOR" ]; then
  echo "UnrealEditor-Cmd not found: $UE_EDITOR" >&2
  echo "Set UE_EDITOR to the UE 5.8 UnrealEditor-Cmd path." >&2
  exit 2
fi
if [ ! -f "$PROJECT/Saved/MechanismExport/AshMechanisms.glb" ]; then
  echo "Missing mechanism export. Run:" >&2
  echo "  node SourceArt/Tools/export_ash_mechanisms.mjs" >&2
  exit 2
fi

mkdir -p "$TMP_ROOT"
if [ ! -e "$TMP_ROOT/Content" ]; then
  ln -s "$PROJECT/Content" "$TMP_ROOT/Content"
fi
cat > "$UPROJECT" <<JSON
{
  "FileVersion": 3,
  "EngineAssociation": "5.8",
  "Category": "",
  "Description": "Standalone Ash mechanism asset importer (no game modules)",
  "Modules": [],
  "Plugins": [
    { "Name": "PythonScriptPlugin", "Enabled": true },
    { "Name": "EditorScriptingUtilities", "Enabled": true }
  ]
}
JSON

AW_MECH_PROJECT_DIR="$PROJECT" "$UE_EDITOR" "$UPROJECT" \
  -run=pythonscript \
  -script="$PROJECT/SourceArt/Tools/import_ash_mechanisms.py" \
  -unattended -nop4 -nullrhi -NoHotReload \
  -stdout -FullStdOutLogOutput
