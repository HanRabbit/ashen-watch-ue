#!/bin/bash
# Usage: capture.sh ABS_LAUNCHER ABS_FRESH_OUT {morning|midday|night}
# Packaged Metal gallery at Cinematic, 1280x720, 100% sampling. Never touches a real save.
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"; cd "$root"
launcher="${1:?absolute launcher}"; out="${2:?fresh absolute output}"; mode="${3:-morning}"
export ASH_REVIEW_QUALITY="${ASH_REVIEW_QUALITY:-2}" ASH_REVIEW_PERCENT=100 ASH_VIEWS="$root/Tools/overhaul_review/views.csv"
case "$mode" in
  morning) export ASH_GALLERY_SKY=game;;
  midday) export ASH_GALLERY_SKY=midday;;
  night)
    fixture="$(dirname "$out")/$(basename "$out")-inputs"; mkdir -p "$fixture"
    python3 - "$root" "$fixture" <<'PY'
import json,sys
from pathlib import Path
root,out=Path(sys.argv[1]),Path(sys.argv[2])
views=[l for l in (root/'Tools/overhaul_review/views.csv').read_text().splitlines() if l and not l.startswith('#')]
court=views[0].split(',',1)[1]
# Hold the court camera while the dusk save runs naturally into night, then shoot every view.
(out/'views.csv').write_text('\n'.join([f'settle{i:02d},{court}' for i in range(46)]+views)+'\n')
cp=json.loads((root/'Tools/cinematic_review/route-checkpoint.json').read_text())
cp['dusk']['doors']['gatehouse']=False; cp['dusk']['bolted']=True
(out/'checkpoint.json').write_text(json.dumps(cp)+'\n')
PY
    export ASH_VIEWS="$fixture/views.csv" ASH_GALLERY_CHECKPOINT="$fixture/checkpoint.json";;
  *) echo 'mode: morning|midday|night' >&2; exit 2;;
esac
bash Tools/cinematic_review/run_route.sh "$launcher" "$out" -AshReviewGallery
python3 Tools/cinematic_review/check_package.py "$out/game.log"
