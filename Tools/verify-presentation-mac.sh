#!/bin/bash
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
engine="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
mkdir -p "$root/Saved/Presentation"
out=$(mktemp -d "$root/Saved/Presentation/review-XXXXXXXX")
echo "Metal review: $out"
"$engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$root/AshenWatch.uproject" -windowed -ResX=1280 -ResY=720 -UseFixedTimeStep -FPS=30 -nosound -unattended -NoLiveCoding -NoAssetRegistryCacheWrite -NoSourceControl -AshIsolatedTest "-AshProfile=$out/profile" "-AshMotionReview=$out" -ExecCmds='Automation RunTests Ashen.Presentation.MotionAndCourt' -TestExit='Automation Test Queue Empty' "-ReportExportPath=$out" "-abslog=$out/editor.log"
python3 - "$out" <<'PY'
import csv,json,re,sys
from pathlib import Path
p=Path(sys.argv[1]);r=json.loads((p/'index.json').read_text(encoding='utf-8-sig'));assert [t['state'] for t in r['tests']]==['Success'], r['tests']
rows=list(csv.DictReader((p/'motion.csv').open()));assert len(rows)==len(list((p/'frames').glob('*.png')))>90
assert all((p/name).stat().st_size>0 for name in ['court.png','ref.png','keep.png','panorama.png','follow.png'])
errors=[line.strip() for line in (p/'editor.log').read_text(errors='replace').splitlines() if '/ThreePlayable/' in line and ('Failed to compile Material' in line or 'Failed to find object' in line)]
assert not errors, errors
log=(p/'editor.log').read_text(errors='replace')
trees=re.search(r'AshDistantScenery: runtime overrides applied to (\d+) components; (\d+) branch-cluster tree sectors \((\d+) trees\)',log)
assert trees and tuple(map(int,trees.groups()))==(43,24,3200), 'missing or partial distant forest override'
surfaces=re.search(r'AshThreeSceneMaterials: evaluated (\d+) mapped slot\(s\), replaced (\d+) on (\d+) component\(s\); missing=(\d+)',log)
assert surfaces and int(surfaces[2])==33 and int(surfaces[4])==0, 'missing scene surfaces'

assert max(float(r['speed_mps']) for r in rows if r['stage']=='sprint')>2.9
print(f'{len(rows)} frames and bone samples: {p}')
PY
