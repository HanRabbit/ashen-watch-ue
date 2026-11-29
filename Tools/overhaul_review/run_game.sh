#!/bin/bash
# Look-dev loop: same gallery driver as run_route.sh, but through the uncooked editor
# binary in -game mode (GIsEditor=false). Final verification still uses a packaged build.
# Usage: run_game.sh ABS_FRESH_OUT {morning|midday|night} [extra args]
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="${1:?fresh absolute output}"; mode="${2:-morning}"; shift 2 || true
case "$out" in /*) ;; *) echo 'output must be absolute' >&2; exit 2;; esac
mkdir "$out" "$out/profile"
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
views="$root/Tools/overhaul_review/views.csv"; cmds="t.MaxFPS 0,r.VSync 0,r.ScreenPercentage 100${ASH_EXTRA_CMDS:+,$ASH_EXTRA_CMDS}"
case "$mode" in
  morning) ;;
  midday) cmds+=',ke AshAtmosphereDirector SetManualPhase Day 180 0';;
  dusk) cmds+=',ke AshAtmosphereDirector SetManualPhase Dusk 20 0';;
  night)
    python3 - "$root" "$out" <<'PY'
import json,sys
from pathlib import Path
root,out=Path(sys.argv[1]),Path(sys.argv[2])
views=[l for l in (root/'Tools/overhaul_review/views.csv').read_text().splitlines() if l and not l.startswith('#')]
court=views[0].split(',',1)[1]
(out/'night-views.csv').write_text('\n'.join([f'settle{i:02d},{court}' for i in range(46)]+views)+'\n')
cp=json.loads((root/'Tools/cinematic_review/route-checkpoint.json').read_text())
cp['dusk']['doors']['gatehouse']=False; cp['dusk']['bolted']=True
(out/'profile/checkpoint.json').write_text(json.dumps(cp)+'\n')
PY
    views="$out/night-views.csv";;
  *) echo 'mode: morning|midday|dusk|night' >&2; exit 2;;
esac
cp "$views" "$out/views.csv"
printf '[AshenWatch.User]\nQuality=%s\n' "${ASH_REVIEW_QUALITY:-2}" > "$out/profile/preferences.ini"
"$ENGINE/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$root/AshenWatch.uproject" /Game/Maps/ThreePlayable -game \
  -NoSplash -windowed -ResX=1280 -ResY=720 -ForceRes -unattended -nosound -novsync -NoLiveCoding -NoAssetRegistryCacheWrite \
  -AshIsolatedTest "-AshCineReview=$out" "-AshProfile=$out/profile" -seconds=240 -stdout -FullStdOutLogOutput \
  "-ExecCmds=$cmds" -AshReviewGallery "$@" > "$out/game.log" 2>&1 || { tail -30 "$out/game.log"; exit 1; }
test -f "$out/result.txt" && cat "$out/result.txt" && grep -q '^PASS ' "$out/result.txt"
