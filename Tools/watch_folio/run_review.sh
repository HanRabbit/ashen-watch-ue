#!/bin/bash
# Genuine cooked UI at two viewport sizes, with disjoint scratch profiles. No editor or user save edits.
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
game="$root/Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command"
out="$(mktemp -d "$root/Saved/FullMigration/folio-final-XXXXXXXX")"
echo "UI capture directory: $out"
for spec in fresh720 resume540; do
  if [ "$spec" = fresh720 ]; then w=1280; h=720; flags=(-AshReviewUI -AshFreshFolio); else w=960; h=540; flags=(-AshReviewUI); fi
  ASH_WIDTH=$w ASH_HEIGHT=$h "$root/Tools/cinematic_review/run_route.sh" "$game" "$out/$spec" "${flags[@]}"
  python3 - "$out/$spec" "$w" "$h" <<'PY'
from pathlib import Path
import sys,struct
p=Path(sys.argv[1]); shots=['title','hud','pause','tasks'] + (['calibrate'] if p.name=='fresh720' else [])
for shot in shots:
    with (p/(shot+'.png')).open('rb') as f:
        head=f.read(24)
    assert head[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>2I', head[16:24])==tuple(map(int,sys.argv[2:])), (p,shot)
print(p.name, 'verified:', ', '.join(shots))
PY
done
