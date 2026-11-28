# Cinematic well local material tint

This is a material-only A/B pass over the existing
`/Game/ThreePlayable/CinematicHero/Materials/M_AW_CinematicHero_Well` asset. It retains the
unique 2K BaseColor/Normal/MetallicRoughness samples, one material slot, mesh, runtime mount,
and source GLB. It adds only:

- vector parameter `AW_WellLocalTint` (linear RGB);
- one `Multiply` after the existing `BaseColor` sample, before `MP_BASE_COLOR`.

No wet-edge or procedural mask is added yet. No map is loaded or saved.

## Apply or tune

Run only after the existing well import succeeds:

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
AW_WELL_TINT="0.90,0.76,0.62" \
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "$PWD/AshenWatch.uproject" -run=pythonscript \
  -script="$PWD/Tools/cinematic_hero/apply_well_material_tint.py" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding
```

Expected log: `ASH_WELL_LOCAL_TINT_OK`. The default multiplier suppresses blue most, green
less, and reduces overall albedo by roughly one fifth. For another A/B, rerun the same command
with a different `AW_WELL_TINT`; the script reuses the existing parameter/multiply. The value can
also be tuned directly in the Material Editor or a future Material Instance.

## Revert

This reconnects the original BaseColor sample directly. It does not delete the tint nodes, so
the operation is reversible:

```bash
AW_WELL_TINT_REVERT=1 \
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "$PWD/AshenWatch.uproject" -run=pythonscript \
  -script="$PWD/Tools/cinematic_hero/apply_well_material_tint.py" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding
```

Expected log: `ASH_WELL_LOCAL_TINT_REVERTED`. Source control provides the final rollback.

## Fresh import order

If `CinematicHero` is imported from scratch, keep this order:

1. Run `Tools/cinematic_hero/import-cinematic-hero-well-mac.sh` to recreate the mesh,
   original three PBR textures and the two-sided material.
2. Run `Tools/cinematic_hero/apply_well_material_tint.py` with the command above.
3. Cook/preview and compare the local material only. Do not run the GLB importer after the
   tint pass, because the importer intentionally recreates the material and will drop the
   added nodes.

## Normal-map check

The source normal is OpenGL-style glTF `+Y`. UE 5.8 Interchange marks the imported normal
texture with one `bFlipGreenChannel` conversion for UE's convention. The existing material
connects that normal texture sample directly to `MP_NORMAL`; this tint script does not touch
the normal chain. Therefore there is exactly one green flip, not a second flip. The script
also refuses to proceed if `MP_NORMAL` has gained an extra remap or if the imported normal
texture reports `bFlipGreenChannel=false`.
