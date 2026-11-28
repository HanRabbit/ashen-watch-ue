# Distant scenery overlay

This directory is isolated from sky/fog/lighting and from ThreeOriginal assets.
It creates only `/Game/ThreePlayable/DistantScenery/*`.

## Asset import (not run by Codex)

```bash
UE='/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd'
PROJ='/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject'
"$UE" "$PROJ" -run=pythonscript \
  -script='/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/ash_distant_scenery/import_assets.py' \
  -unattended -NullRHI -NoAssetRegistryCacheWrite -NoSourceControl \
  -abslog=/tmp/pres-import_assets.log
```

Readback only:

```bash
AW_DISTANT_SCENERY_VERIFY=1 "$UE" "$PROJ" -run=pythonscript \
  -script='/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/ash_distant_scenery/import_assets.py' \
  -unattended -NullRHI -NoAssetRegistryCacheWrite -NoSourceControl \
  -abslog=/tmp/pres-import_assets-verify.log
```

`Interchange` nests GLB output under
`.../StaticMeshes/DistantFirs/StaticMeshes/`. The importer recursively finds
those two meshes, moves them to the flat contract path, and on later runs
reuses the flat assets without re-importing.

## Runtime

`UAshDistantSceneryWorldSubsystem` spawns `AAshDistantSceneryOverlay` only on
`ThreePlayable`. It:

- reads `AAshAtmosphereDirector::GetCurrentSkyKey()` every 0.1 s and rebuilds
  the Web air colour from `FogColor`, `HorizonColor` and `StarIntensity`;
- feeds linear colours directly, with no second gamma;
- wraps emissive output in `EyeAdaptationInverse`;
- preserves every original tree instance transform and custom RGB;
- re-renders near/mid firs with a 675-triangle irregular branch-cluster mesh and
  far firs with a 40-triangle broken-edge LOD;
- leaves aperture/lighting/map assets untouched.

## Offline checks

```bash
python3 Tools/ash_distant_scenery/check_spec.py
```

Expected:

```text
NEAR triangles=675 branches=31
FAR  triangles=40 branches=8
IMPORT recursive GLB discovery + flat rename/reuse: OK
MATERIAL live-air + EyeAdaptationInverse + no scene-light gamma: OK
OVERLAY transform/RGB preservation + dynamic atmosphere: OK
```
