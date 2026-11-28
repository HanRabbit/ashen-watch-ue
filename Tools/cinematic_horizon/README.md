# GreywackeCrest horizon mount

Material/geometry source: `SourceArt/cinematic_dressing/GreywackeCrest.glb`
(400,000 source triangles, imported Nanite at 399,998 LOD0). Cook-visible asset:

```text
/Game/ThreePlayable/CinematicDressing/SM_GreywackeCrest.SM_GreywackeCrest
```

This is an independent map-scoped, read-only assembly function. It does not
modify the existing distant-scenery overlay, importer, map, or lighting.

## Call entry

```cpp
#include "AshHorizonCrest.h"

AshAssembleHorizonCrest(InWorld);
```

The function self-checks for `ThreePlayable`, spawns one `RF_Transient`
`AStaticMeshActor`, disables collision/navigation, keeps the imported PBR
material, and returns if the actor with the marker already exists.

- Marker tag: `AshHorizonCrest_Greywacke`
- Log: `ASH_HORIZON_CREST_MOUNTED`

## Placement and visual check

The previous shallow central fit left a horizontal edge visible against the sky. The current fit uses
the 78,343 distinct vertices in the lowest 12% of the rotated/scaled source. At this site their actual
authored ground spans 24.77–80.60 m. The highest (rock minus ground) difference over this skirt is
−1.65 m; the summit still clears its own local terrain by 60.84 m. The mesh transform is recorded in
`generated/greywacke_crest_placement.json`; the fitter derives these numbers from triangles, not a chosen
mean or screenshot. The final cooked `extra/crest-parapet` and `extra/crest-panorama` views are the visual
acceptance; a ground-level player sees a different composition from the elevated diagnostic view.

## Re-run

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
python3 Tools/cinematic_horizon/fit_greywacke_crest.py
```

No Unreal process is started by this tool.
