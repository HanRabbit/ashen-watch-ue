#!/bin/bash
# UE-only donor sampling in an isolated scratch project. No mannequin mounts or donor assets in the game.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); engine=${UE_ENGINE:-'/Users/Shared/Epic Games/UE_5.8/Engine'}
out="$root/Saved/StrideReview"; sample="$out/source-project"; tool="$root/Tools/stride_revision"
mkdir -p "$sample/Content/Characters" "$root/Saved/QuietWatchBake"
if [[ ! -d "$sample/Content/Characters/Mannequins" ]]; then
    cp -R "$engine/../Templates/TemplateResources/High/Characters/Content/Mannequins" "$sample/Content/Characters/"
fi
printf '%s\n' '{"FileVersion":3,"Plugins":[{"Name":"PythonScriptPlugin","Enabled":true},{"Name":"EditorScriptingUtilities","Enabled":true}]}' > "$sample/Sample.uproject"
cmd="$engine/Binaries/Mac/UnrealEditor-Cmd"
run() { "$cmd" "$1" -unattended -NullRHI -NoSourceControl -run=pythonscript "-script=$2" "-abslog=$out/$3.log"; }
AW_STRIDE_SOURCE="$out/template-jog.json" run "$sample/Sample.uproject" "$tool/export_jog.py" sample
AW_QUIET_BAKE=0 AW_QUIET_VERIFY=0 run "$root/AshenWatch.uproject" "$root/Tools/warden/quiet_watch_assets.py" export-skin
"${ASH_PYTHON:-python3}" "$tool/fit_field_run.py"
for verify in 0 1; do AW_FIELD_VERIFY=$verify run "$root/AshenWatch.uproject" "$tool/bake_field_run.py" "bake$verify"; done
