# ThreePlayable courtyard/near-building surfaces

This pass is intentionally limited to the courtyard and near/mid-building stone,
wood, floor, well, and door surfaces. Far scenery, trees, mountains, Blockout,
ThreeOriginal, and every map package are out of scope.

## Runtime integration

`UAshThreeSceneMaterialSubsystem` is a `UWorldSubsystem` and starts automatically
on `ThreePlayable`/PIE. It matches components by their `UStaticMesh` package path
and the material actually assigned to each component slot; a numeric slot index
alone never overrides a custom replacement. Actor labels are not used, so the mapping survives cooking and
packaging.

The subsystem changes component material overrides at runtime only. It does not
load, save, or modify the level package. Editor viewport materials remain the
original imported assets; PIE and packaged runs receive the replacement
materials.

## Source UV/tiling contract

The targeted GLB materials use UV0 directly and contain no
`KHR_texture_transform`. The generator verifies this for every targeted material
and samples `TextureCoordinate(0)` with U/V tiling fixed at 1.0. World-position
noise only modulates colour and never replaces the texture UVs, so the authored
tile size is preserved.

## Generate the material assets

Close any editor process that may hold the target assets, then run:

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
bash Tools/ue/build-three-playable-surfaces-mac.sh
```

The script writes only:

```text
/Game/ThreePlayable/Scene/Materials/
  M_AW_SceneSurface_AO
  M_AW_SceneSurface_NoAO
  MI_AW_Scene_*
```

The 32 generated Material Instances cover 33 component slots (the chapel doors share one). They
preserve the authored glTF BaseColorFactor, normal scale, roughness factor,
metallic factor, BaseColor/Normal/MR/AO texture references, and mesh UV0 tiling.
They add the Web renderer's cool-desaturated stone response, direct AO cavity
darkening, matte wood roughness remap, controlled specular, and low-frequency
world-space colour variation.

## Compile and inspect

After the assets exist, compile once and open `ThreePlayable` in PIE:

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
/Users/Shared/Epic Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh \
  AshenWatchEditor Mac Development \
  -Project="$PWD/AshenWatch.uproject" -WaitMutex -NoHotReloadFromIDE
```

The subsystem logs a summary containing `AshThreeSceneMaterials: evaluated ...`
and warns with the exact missing material if generation was not run first.
