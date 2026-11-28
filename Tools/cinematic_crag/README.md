# RidgeCrag integration

Offline-only mount for the authored Hyper3D `RidgeCrag.glb`. This directory does
not generate a replacement rock, edit a map, edit another material, or start
Unreal.

## Authority

- Source: `SourceArt/cinematic_dressing/RidgeCrag.glb`
  - 340,000 triangles, 375,255 vertices
  - sha256 `94b7fa7af7105de9ffec1867e8f00fa6dcc2f7ee7f7adbbc250da7f2c03ec07e`
- Keep transaction authority: `Tools/cinematic_keep/generated/ridge_keep_placement.json`
- Terrain: the 16 authored `SM_Land_*` meshes in `SourceArt/three/scenery/Scenery.glb`
- UE asset contract: `/Game/ThreePlayable/CinematicDressing/SM_RidgeCrag`
- Runtime mount: `Source/AshenWatch/{Public,Private}/AshDistantSceneryOverlay.*`

The keep's existing 84-triangle foundation remains the safe footing. `RidgeCrag`
is deliberately excluded from `bKeepCutReady`: missing/invalid crag bounds or a
failed crag registration keeps the foundation visible and does not veto the
atomic keep-cut transaction. Once the crag registers, the foundation is hidden;
it is never the visible hero base.

## Final offline fit

- yaw: `120 deg`
- uniform scale: `53.79596727466315`
- UE component location: `(14170.571663921986, 9112.092893000576, 2039.4013266104957) cm`
- crag world Z: `-10.843 m .. 51.546 m`
- keep base: `50.055 m`
- sampled ring terrain: `13.360 m .. 49.872 m`
- ground crossing: `72/72` rays
- crag bottom is `24.2 m` below the lowest sampled ring terrain
- maximum crag height inside the full keep footprint: `1.491 m` above the
  keep base; no vertex exceeds `1.50 m`
- inner 90% footprint maximum: `1.491 m`
- the real crag is uniformly scaled; no procedural mesh, no duplicated keep

The selected yaw came from a contact sheet of 13 real-model rotations using the
actual `keep` and `ridge-from-walkway` cameras. `120 deg` is the smallest
credible support scale and presents the weathered corner to the southwest art
camera. The auto-ranked yaw is retained in the report for audit, but the shipped
transform is the reviewed yaw, not the raw score winner.

## Review artifacts

- Combined sheet: `Tools/cinematic_crag/generated/RidgeCrag-offline-review.jpg`
- Raw GLB anatomy: `Tools/cinematic_crag/generated/anatomy/anatomy-sheet.jpg`
- Clean/baseline composite: `Tools/cinematic_crag/generated/review/composite-sheet.jpg`
- Placement: `Tools/cinematic_crag/generated/ridge_crag_placement.json`
- Full metrics: `Tools/cinematic_crag/generated/ridge_crag_fit_report.json`
- Handoff manifest: `Tools/cinematic_crag/generated/review-manifest.json`
- Static acceptance: `Tools/cinematic_crag/generated/offline-check.txt`

All previews are Blender/EEVEE composites of the real GLBs. They are not UE
captures; final acceptance requires the owner's independent UE film review.

## Re-run

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue

python3 Tools/cinematic_crag/fit_ridge_crag.py
python3 Tools/cinematic_crag/check_ridge_crag.py

/Applications/Blender.app/Contents/MacOS/Blender -b \
  --python Tools/cinematic_crag/render_crag_anatomy.py
/Applications/Blender.app/Contents/MacOS/Blender -b \
  --python Tools/cinematic_crag/render_crag_composite.py
/Applications/Blender.app/Contents/MacOS/Blender -b \
  --python Tools/cinematic_crag/render_crag_diagnostic.py
```

The main thread owns `Tools/cinematic_dressing/import_dressing.py`, UE import,
build, cooking and device capture. This mount assumes `SM_RidgeCrag` uses a
standard glTF import with the source pivot/orientation preserved (no recenter),
and keeps its own imported PBR material; the overlay never assigns `StoneMID`
to it. The importer should enable Nanite and preserve the full 340k-triangle LOD0.
