#!/bin/bash
# Use an independent UE process; never switch an existing editor to the migration map.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
PROJ="$ROOT/AshenWatch.uproject"
CMD="$ENGINE/Binaries/Mac/UnrealEditor-Cmd"
OUT="$ROOT/Saved/FullMigration"
mkdir -p "$OUT"
py() { "$CMD" "$PROJ" -run=pythonscript "-script=$ROOT/Tools/ue/$1.py" -unattended -NullRHI -NoSourceControl "-abslog=$OUT/$1.log"; }
case "${1:-test}" in
  build)
    for target in AshenWatchEditor AshenWatch; do "$ENGINE/Build/BatchFiles/Mac/Build.sh" "$target" Mac Development "-Project=$PROJ" -WaitMutex -NoHotReloadFromIDE; done;;
  assemble)
    py create_playable; py import_three_doors; py import_three_day_props;;
  test)
    # Timestamped output prevents mistaking an old report for the current run.
    R="$(mktemp -d "$OUT/report-XXXXXXXX")"
    "$CMD" "$PROJ" -unattended -NullRHI -NoSound -NoLiveCoding -NoAssetRegistryCacheWrite -ExecCmds='Automation RunTests Ashen' -TestExit='Automation Test Queue Empty' -AshIsolatedTest "-AshProfile=$R/Profile" "-ReportExportPath=$R" "-abslog=$R/editor.log"
    python3 - "$R/index.json" <<'PY'
import json,sys
p=sys.argv[1]; r=json.load(open(p,encoding='utf-8-sig')); tests=r['tests']; names={t['fullTestPath'] for t in tests}
assert all(any(n.startswith(s) for n in names) for s in ('Ashen.Walk.','Ashen.Playable.','AshenSim.Level.','AshenSim.Collision.','AshenSim.Day.','Ashen.FullRun.','AshenSim.Night.','AshenSim.Nav.','AshenSim.Ghost.','AshenWatch.Checkpoint.','AshenWatch.Atmosphere.','AshenWatch.Film.','AshenWatch.Yard.','Ashen.UI.')), names
assert all(t['state']=='Success' for t in tests), [(t['fullTestPath'],t['state']) for t in tests if t['state']!='Success']
print(f'{len(tests)} tests passed: {p}')
PY
    ;;
  gpu)
    R="$(mktemp -d "$OUT/gpu-XXXXXXXX")"
    echo "Metal viewport report: $R"
    "$ENGINE/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PROJ" -windowed -ResX=1280 -ResY=720 -nosound -unattended -NoLiveCoding -NoAssetRegistryCacheWrite -NoSourceControl -AshIsolatedTest "-AshProfile=$R/Profile" "-AshTitleScreenshot=$R/title.png" "-AshCalibrateScreenshot=$R/calibrate.png" "-AshNightScreenshot=$R/night.png" "-AshNightLandscape=$R/night-keep.png" "-AshPlayScreenshot=$R/tutorial.png" "-AshCourtScreenshot=$R/court.png" -ExecCmds='Automation RunTests Ashen.Playable' -TestExit='Automation Test Queue Empty' "-ReportExportPath=$R" "-abslog=$R/editor.log"
    python3 - "$R" <<'PYGPU'
from pathlib import Path
import json,sys
root=Path(sys.argv[1]); tests=json.loads((root/'index.json').read_text(encoding='utf-8-sig'))['tests']
assert {t['fullTestPath'] for t in tests if t['state']=='Success'} == {'Ashen.Playable.RealInput','Ashen.Playable.DuskDiskToLiveNight'},tests
assert all((root/name).stat().st_size>0 for name in ('title.png','calibrate.png','tutorial.png','court.png','night.png','night-keep.png'))
bad=[s for s in (root/'editor.log').read_text(errors='replace').splitlines() if '/ThreePlayable/' in s and 'Failed to compile Material' in s]
assert not bad, bad
print(f'Metal PIE passed; viewports and report: {root}')
PYGPU
    ;;
  smoke)
    # Load, walk, interact and render through the archived launcher. The driver uses
    # a fresh profile within the signed app's writable cache; real saves stay intact.
    R="$(mktemp -d "$OUT/packed-XXXXXXXX")"
    echo "Packaged Metal smoke report: $R"
    "$ROOT/Tools/cinematic_review/run_route.sh" "$OUT/Archive/Mac/Play-ThreePlayable.command" "$R/route"
    python3 "$ROOT/Tools/cinematic_review/check_package.py" "$R/route/game.log"
    ;;
  package)
    "$0" build
    "$ENGINE/Build/BatchFiles/RunUAT.sh" BuildCookRun "-project=$PROJ" -noP4 -unattended -targetplatform=Mac -clientconfig=Development -nocompileeditor -cook -stage -pak -package -archive -map=/Game/Maps/ThreePlayable -cmdline=/Game/Maps/ThreePlayable "-stagingdirectory=$OUT/Staged" "-archivedirectory=$OUT/Archive"
    # Incremental UAT can archive newly written IoStore files under an older app seal.
    # This local Development target uses the ad-hoc identity and the existing sandbox entitlements.
    bundle="$OUT/Archive/Mac/AshenWatch.app"
    if ! codesign --verify --deep --strict "$bundle"; then
      codesign --force --sign - --timestamp=none --preserve-metadata=identifier,entitlements,flags,runtime "$bundle"
      codesign --verify --deep --strict "$bundle"
    fi
    cp -p "$ROOT/Tools/Play-ThreePlayable.command" "$ROOT/Tools/Play-GlobalLumen.command" "$OUT/Archive/Mac/";;
  *) echo "usage: $0 {build|assemble|test|gpu|package|smoke}" >&2; exit 2;;
esac
