#!/bin/bash
# Desk-side startup smoke. Use a scratch profile; do not modify the archived game or user saves.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
engine=${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}
mkdir -p "$root/Saved/LanternBoot"
out=$(mktemp -d "$root/Saved/LanternBoot/smoke-XXXXXXXX")
if [ "$#" -gt 0 ]; then
    binary=$1
    launch=(/Game/Maps/ThreePlayable -ansimalloc)
else
    binary="$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor"
    launch=("$root/AshenWatch.uproject" /Game/Maps/ThreePlayable -game)
fi
printf 'Boot logs: %s\n' "$out"
for mode in normal bypass; do
    mkdir "$out/$mode"
    extra=(-seconds=22)
    [ "$mode" != bypass ] || extra+=(-NoLoadingScreen)
    "$binary" "${launch[@]}" -NoSplash -windowed -ResX=1280 -ResY=720 -ForceRes \
        -unattended -nosound -novsync -NoLiveCoding -NoAssetRegistryCacheWrite \
        -AshIsolatedTest "-AshProfile=$out/$mode" -stdout -FullStdOutLogOutput \
        "${extra[@]}" > "$out/$mode.log" 2>&1
done
python3 - "$out" <<'PY'
import re, sys
from pathlib import Path
root = Path(sys.argv[1]); normal = (root/'normal.log').read_text(errors='replace')
bypass = (root/'bypass.log').read_text(errors='replace')
marks = ['paint=loading', 'title-ready=100', 'paint=handoff step=4', 'released']
lines = re.findall(r'ASH_LANTERN_BOOT (.+)', normal)
assert len(lines) == len(marks) and all(s.startswith(p) for s, p in zip(lines, marks)), lines
assert all('Bringing World /Game/Maps/ThreePlayable.' in log for log in (normal, bypass))
assert 'ASH_LANTERN_BOOT' not in bypass
assert 'LanternRegister.otf' in normal and 'Failed to load font' not in normal
print('PASS startup screen loaded its CJK face, handed off at 100%, faded, and respected -NoLoadingScreen.')
PY
