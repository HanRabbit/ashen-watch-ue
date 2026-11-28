# StormFir (Hyper3D generation and UE material repair)

## Source and asset

- Generation ID: `fe2412cb-eeac-459c-9d81-ec7986f10668`
- Raw GLB: `Tools/cinematic_forest/generated/StormFir.raw.glb`
- Normalized source: `SourceArt/cinematic_dressing/StormFir.glb`
- UE mesh: `/Game/ThreePlayable/CinematicDressing/SM_StormFir`
- Height / pivot: `1250 cm`, trunk-base center at `(0,0,0)`
- LOD0: `179,992` triangles, Nanite enabled, no collision
- Runtime use: ISM with the project material below

## Why the first runtime render looked like ice

This was **not** a normal-map-as-BaseColor binding error.

Read-only inspection of the embedded GLB textures found:

| parameter | embedded image | finding |
| --- | --- | --- |
| BaseColorTexture | `texture_diffuse` | valid albedo, but cyan itself; mean RGB about `(83,119,128)` |
| NormalTexture | `texture_normal` | correct tangent-space normal map; mean about `(127,127,252)` |
| MetallicRoughnessTexture | `texture_metallic-texture_roughness` | ORM; R is `255` everywhere, G is roughness, B is effectively unused |

The generic Interchange graph correctly sampled BaseColor, Normal, and ORM,
but interpreted ORM.R as metallic. The result was full metallic needles plus
a cyan albedo, hence the blue-white ice appearance and strong specular rim.

## Project-local material fix

`fix_storm_fir_material.py` rebuilds only this project-local master:

```text
/Game/ThreePlayable/CinematicDressing/Source/StormFir/StormFir/Materials/M_StormFir_Default
```

It preserves the existing chain:

```text
SM_StormFir slot
  -> model.model MIC
  -> MI_StormFir_Default MIC
  -> M_StormFir_Default Material
```

The explicit graph is:

- UV0 from the source mesh
- `BaseColorTexture` -> cyan/bark mask + source-luminance detail -> deep ink-green needles and brown-gray bark
- `NormalTexture` (normal sampler) -> `MP_NORMAL`
- `MetallicRoughnessTexture.G` -> matte canopy roughness (`0.82..0.98`)
- constant `Metallic = 0.0` (ORM.R is deliberately not used)
- constant `Specular = 0.06`
- two-sided, Nanite usage, and ISM usage flags persisted on the local master

The real authored 2048 px BaseColor and Normal textures remain bound. No
normal map is promoted to BaseColor, no texture is synthesized as a flat
replacement, and `/InterchangeAssets/gltf/M_Default` is never modified.

## Commands

Build/save the material in a fresh NullRHI commandlet:

```bash
UE='/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd'
PROJ='/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject'
"$UE" "$PROJ" -run=pythonscript \
  -script="$PWD/Tools/cinematic_forest/fix_storm_fir_material.py" \
  -unattended -NullRHI -NoSourceControl \
  -abslog=/tmp/aw-storm-fir-material-fix.log
```

Verify it again in a separate fresh process:

```bash
"$UE" "$PROJ" -run=pythonscript \
  -script="$PWD/Tools/cinematic_forest/verify_storm_fir_material.py" \
  -unattended -NullRHI -NoSourceControl \
  -abslog=/tmp/aw-storm-fir-material-verify.log
```

Neither command opens or saves a map, cooks, or changes runtime C++.

## Same-camera review

The established forest views are in `Tools/cinematic_review/forest-views.csv`.
The same packaged-build gallery command is:

```bash
Tools/cinematic_review/run_release_mac.sh \
  /absolute/output/directory forest
```

The `fir-current` half is the authored StormFir; `fir-legacy` is the
procedural fallback branch geometry. Use a build made after this material
pass to compare the same `fir-rampart`, `fir-northwalk`, and
`fir-stand-detail` cameras. The expected result is dark green needles,
brown-gray trunks, no cyan fringe, and no mirror-like white highlights.

For an uncooked project-content review (no Build/Cook, no map save), the same
review can be run with the editor in game mode:

```bash
out=/tmp/aw-storm-fir-review-$(date +%H%M%S)
mkdir -p "$out/profile"
cp Tools/cinematic_review/forest-views.csv "$out/views.csv"
UE='/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor'
"$UE" AshenWatch.uproject /Game/Maps/ThreePlayable -game \
  -windowed -ResX=1280 -ResY=720 -ForceRes -unattended -nosound -novsync \
  -NoSourceControl -NoAssetRegistryCacheWrite -AshIsolatedTest \
  -AshCineReview="$out" -AshProfile="$out/profile" -seconds=210 \
  -stdout -FullStdOutLogOutput -ExecCmds='t.MaxFPS 0,r.VSync 0' \
  -AshReviewGallery
```

The completed same-camera run is recorded at:

```text
Saved/CinematicReview/stormfir-material-fix-115229/
  same-camera-before-after.jpg
  review.json
  fir-*.png
```

It passed the gallery capture and the `fir-stand-detail` view now shows the
real 2048 px needle/trunk detail in deep green and brown-gray, with no cyan
ice skin. A packaged `.app` must still be cooked after this source change;
this project asset pass did not cook or repackage it.

The reusable comparison command is:

```bash
python3 Tools/cinematic_forest/compare_material_review.py \
  Saved/CinematicReview/repair-113559/forest \
  /absolute/path/to/new/capture \
  Saved/CinematicReview/stormfir-material-fix
```
