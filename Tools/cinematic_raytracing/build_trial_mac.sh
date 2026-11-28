#!/bin/bash
# A separate APFS project/cook: never experiments on the player's main package or current editor project.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); trial=${1:?supply a NEW absolute scratch directory on this APFS volume}
[[ "$trial" == /* && ! -e "$trial" ]] || { echo 'fresh absolute path required' >&2; exit 2; }; mkdir "$trial"
for d in AshenWatch.uproject Build Config Content Plugins Source Tools; do cp -cR "$root/$d" "$trial/"; done
python3 - "$trial/Config/DefaultEngine.ini" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text();a='[/Script/Engine.RendererSettings]';assert s.count(a)==1;s=s.replace(a,a+'\nr.RayTracing=True\nr.SkinCache.CompileShaders=True',1)
s+='''
[SystemSettings]
; Trial: trace reflective rays, not the entire lighting solution. Keep virtual shadows / software GI.
r.RayTracing.EnableOnDemand=1
r.RayTracing.Enable=1
r.RayTracing.Shadows=0
r.Lumen.HardwareRayTracing=1
r.Lumen.Reflections.HardwareRayTracing=1
r.Lumen.ScreenProbeGather.HardwareRayTracing=0
r.Lumen.ScreenProbeGather.ShortRangeAO.HardwareRayTracing=0
r.Lumen.RadianceCache.HardwareRayTracing=0
r.LumenScene.DirectLighting.HardwareRayTracing=0
r.LumenScene.Radiosity.HardwareRayTracing=0
r.Lumen.TranslucencyVolume.HardwareRayTracing=0
''';p.write_text(s)
PY
"$trial/Tools/verify-playable-mac.sh" package
