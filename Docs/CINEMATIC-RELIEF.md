# Chapel Bell Keeper relief

## Asset and import

- Source: `SourceArt/cinematic_hero/BellKeeper.glb`
- SHA-256: `5f0a5205107bf46e6d59e20c17c0ec5d0d2741827633c8ad24677ff5b2fc4c2e`
- Importer: `Tools/cinematic_relief/import_relief.py`
- Import report: `Tools/cinematic_relief/import-report.json`
- Cook-visible mesh: `/Game/ThreePlayable/CinematicRelief/SM_BellKeeper.SM_BellKeeper`

The imported asset has one material slot, three 2048x2048 PBR textures, Nanite enabled, and
180,000 LOD0 triangles. The GLB front is local `+Y`; its pivot is the GLB origin, not the
bounding-box center. The mesh bounds in UE centimeters are:

```text
min  (-51.756233, -26.396948, -94.982544)
max  (51.595539,  26.189692,  94.951447)
```

## Runtime mount

There is one runtime path only: `UAshCinematicHeroWellSubsystem::OnWorldBeginPlay` calls
`AshMountChapelCarving(InWorld)` from `Source/AshenWatch/Private/AshChapelCarving.cpp`.
It spawns one transient `AStaticMeshActor`; it never loads, saves, or edits a map.

- Runtime marker tag: `AshChapelBellKeeper`
- Success log marker: `ASH_CHAPEL_RELIEF_MOUNTED`
- Collision, overlap, and navigation contribution: disabled
- Wall face used: chapel west wall at `X=1300cm`; outward normal is courtyard `-X`
- Door center: `(1325, -1650)cm`; door opening `Y=[-1740, -1560]cm`

The source is scaled uniformly from its `189.934cm` height to `110.000cm`.

| Value | Result |
|---|---:|
| Uniform scale | `0.5791485725` |
| Scaled width | `59.856cm` |
| Scaled depth | `30.455cm` |
| Mount height above chapel platform | `110.000cm` |
| Platform top | `Z=45.000cm` |
| Relief bottom / top | `Z=155.000 / 265.000cm` |
| Back plane / wall clearance | `X=1299.900cm` / `1mm` |

Expected placement from the imported bounds:

```text
actor location  (1284.612, -1474.953, 210.009) cm
actor rotation  (Pitch=0, Yaw=90, Roll=0) deg
actor scale     (0.579149, 0.579149, 0.579149)
world bounds    min (1269.445, -1504.928, 155.000)
                max (1299.900, -1445.072, 265.000)
```

Yaw `+90` sends local `+Y` to world `-X`, so the figure faces the courtyard. The relief's
near edge is `55.072cm` clear of the south door jamb and it has no collision, so it does not
block the doorway or passage.

## Screenshot cameras

All cameras are UE centimeters, landscape 16:9. FOV is horizontal. Aim with the look-at
target (or the listed `Pitch/Yaw`); `Roll=0`.

| Shot | Camera location | Look-at target | FOV | Rotator (Pitch, Yaw, Roll) |
|---|---|---:|---:|---|
| Full relief + door edge | `(1065, -1315, 160)` | `(1284.612, -1474.953, 210.009)` | `60` | `(10.430, -36.068, 0)` |
| Tight relief detail | `(1085, -1420, 185)` | `(1284.612, -1474.953, 210.009)` | `50` | `(6.888, -15.392, 0)` |
| Door / approach context | `(1060, -1280, 165)` | `(1284.612, -1535.000, 215.000)` | `65` | `(8.370, -48.625, 0)` |

The first two cameras sit on the chapel approach/platform inside the arcade; they do not use
the player pawn or modify the map. Search logs for `ASH_CHAPEL_RELIEF_MOUNTED` and the scene
for tag `AshChapelBellKeeper` after entering `ThreePlayable`.
