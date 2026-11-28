# Cinematic courtyard/chapel surfaces

Scope is limited to the courtyards, chapel, gatehouse, landings, doors, well and
near/mid-building surfaces targeted by `AshThreeSceneMaterials.cpp`. This pass
does not touch maps, lights, fog, gameplay, post process, Blockout, or
`ThreeOriginal` source assets.

## Evidence before the change

- The imported Web GLBs embed mostly 128–1024 px textures. Several visible floor
  and roof surfaces are therefore below the resolution of the playable camera.
- The same project already contains 2K/4K CC0 scans under
  `SourceArt/textures/`; the sibling Web source supplies the missing real scans
  for ashlar, old paving, rubble, cobble, interior tile and planks.
- Authored GLB UV density is not uniform: measured area-weighted face scale is
  `0.30–11.75 m` per texture repeat. A straight image swap would create huge
  floor slabs or microscopic roof tiles.
- The current material generator pinned every UV to a `1.0` tiling, so it could
  preserve the source image but could not correct a physically wrong repeat.
- Rotating a normal-mapped UV without correcting the sampled tangent-space
  normal bends the lighting response. The normal correction is now built into
  the material graph.

## Runtime binding contract

The generated Material Instance package set remains exactly the one consumed by
`Source/AshenWatch/Private/AshThreeSceneMaterials.cpp`:

- `33` runtime slots
- `32` distinct `MI_AW_Scene_*` packages
- the two chapel door meshes intentionally share
  `MI_AW_Scene_Door_ChapelOak`
- source mesh/slot/source-MI/replacement-MI tuples are checked against the C++
  binding table by `Tools/cinematic_surfaces/validate_surfaces.py`

No map or level package is loaded or saved. No material binding outside the
generated `/Game/ThreePlayable/Scene` assets is changed.

## Real scan sources

The generator uses `13` scan sets:

- existing project 2K/4K scans: `castle_wall_varriation`,
  `monastery_stone_floor`, `medieval_wood`, `roof_slates_02`,
  `brown_mud_leaves_01`
- newly staged CC0 scans: `medieval_blocks_03`, `stone_pavers`,
  `rustic_stone_wall_02`, `cobblestone_large_01`, `worn_tile_floor`,
  `weathered_planks`, `wood_planks_dirt`, `grey_roof_tiles`

New real scans are staged in `SourceArt/cinematic_surfaces/` as diffuse, normal
and packed ARM images. `manifest.json` records source hashes, dimensions,
license and the OpenGL normal convention. Existing `Content/Textures` packages
are never rewritten.

When the Unreal generator runs, only the staged scans are imported into
`/Game/ThreePlayable/Scene/Textures/Cinematic/`. The generated Material
Instances hold hard references to those textures, so cooking includes them.

## Physical scale

For every targeted GLB material the generator reads the actual triangle
positions and UV0, then computes an area-weighted median metres-per-UV-unit.
The generated `UVScale` is:

```text
UVScale = authored_repeat_metres / target_repeat_metres
```

Current calibration targets `1.2–4.0 m` per scan tile depending on family, with
a measured generated scale range of `0.18753–3.91716`. This corrects, for
example:

- main paving (`Arch11_Flag`): `11.75 m -> 3.00 m`
- rough wall: `4.50 m -> 2.00 m`
- cobble: `3.60 m -> 1.60 m`
- well roof: `3.16 m -> 1.60 m`
- courtyard earth: `1.32 m -> 1.30 m`

All generated values are listed per material in
`Tools/cinematic_surfaces/validation.latest.json`.

## Non-repeating response

- Base, normal and ARM channels sample the same transformed UV, so seams and
  physical scale stay aligned.
- `PerInstanceRandom` adds per-primitive UV rotation. Structural families are
  deliberately capped: ashlar `±0.6°`, slate `0°`, wood `≤±0.66°`; rubble and
  rough stone receive the larger `±~4–6°` variation.
- The normal map is resampled with the UV, then its tangent-space XY is rotated
  by the inverse angle (`R(-theta)`) before `DeriveNormalZ`. Detail normals use
  the same correction.
- A second sample of the same real scan at `1.57–1.83x` UV scale adds
  non-aligned material detail at close range.
- Three-level world-space noise provides macro colour variation; a one-level
  world-space wear noise plus a `35–160 cm` height mask creates damp/dirt
  accumulation and local, non-tiled wear. No gameplay state or lighting data is
  read or modified.
- The original glTF BaseColor factor, normal scale, roughness factor, metallic
  factor and vertex-colour tint usage are preserved as multipliers.
- UE 5.8 may report `False` from `set_material_instance_texture_parameter_value`
  on a freshly created MIC even when the override was applied. The setter
  return is therefore diagnostic only; acceptance requires the post-update
  override flag plus texture readback to match the generated scan.

## Metal/cook settings

Staged textures are imported and saved with:

- diffuse: sRGB, `TC_DEFAULT`, world LOD group
- normal: linear, `TC_NORMALMAP`, world-normal LOD group, authored green channel
  preserved (no double inversion)
- ARM: linear, `TC_MASKS`, R=AO, G=roughness, B=metallic
- wrap address, no alpha compression, no forced downscale, normal mip generation

The material is opaque default-lit, uses only stock Material Expression nodes,
does not use custom HLSL, Virtual Textures, Nanite, runtime texture creation or
map-side state. Generated textures are hard-referenced from the cooked MIs and
`/Game/ThreePlayable` is already an always-cook directory.

## Generate

Close any editor process that holds the target assets, then run:

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
bash Tools/ue/build-three-playable-surfaces-mac.sh
```

The wrapper invokes the existing UE Python entry point and writes only generated
assets under `/Game/ThreePlayable/Scene`. It does not build C++, open a map or run
a commandlet for map editing.

## Offline validation

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
python3 Tools/cinematic_surfaces/prepare_textures.py --check
python3 Tools/cinematic_surfaces/validate_surfaces.py
```

Latest static validation:

```json
{
  "status": "ok",
  "runtime_binding_rows": 33,
  "generator_binding_rows": 33,
  "distinct_generated_mis": 32,
  "scan_sets": 8,
  "staged_texture_files": 24,
  "uv_scale_range": {
    "min": 0.18753,
    "max": 3.91716
  }
}
```

`scan_sets` here counts only the eight newly staged scan sets; the generator uses
five additional real scans already present in the project. Per-material measured
repeat, target repeat, UV scale and UV handedness counts are in
`Tools/cinematic_surfaces/validation.latest.json`.

Expected generation log markers:

```text
ASH_SCENE_SURFACE_UV0_OK
ASH_SCENE_SURFACE_SCALE_OK
ASH_SCENE_SURFACE_SLOTS_OK
ASH_SCENE_SURFACE_SOURCE_BINDINGS_OK
ASH_SCENE_SURFACE_MASTER
ASH_SCENE_SURFACE_LAZY_SETTER_OK
ASH_SCENE_SURFACE_INSTANCE
ASH_SCENE_SURFACE_OK: 32 distinct instances, 33 mapped slots
```
