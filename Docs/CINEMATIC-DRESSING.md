# Cinematic dressing: CoopersBench + ChoirLectern

Runtime-only placement for the two authored Hyper3D props. No map package is
loaded, saved or modified. No existing sim/nav route or collision data asset is
edited.

## Source inspection

Actual source files now present on disk:

| prop | source GLB SHA-256 | source bounds (UE cm) | target |
|---|---|---|---|
| `CoopersBench` | `0339962d50965ea7e969f0eb6042f43a48e597f73da54cf25f2fdbd3d7cbd855` | `124.10 x 189.78 x 134.14` | long axis 165 cm |
| `ChoirLectern` | `165e6b03eb9704551365145944cd5141a3b9f6c946aaaed018246f8d44441e9a` | `112.92 x 93.12 x 189.92` | height 140 cm |

Source orientation was checked with four orthographic views:

- CoopersBench: local `+Y` is the long bench axis; the tool-wear/front side is
  local `-X`. It has no baked transform.
- ChoirLectern: local `-Y` is the open-book/front side; local `Z` is the 1.899 m
  height. It has no baked transform.

Runtime fitting uses `UStaticMesh::GetBoundingBox()` rather than guessed pivots:
the bench is uniformly scaled to 165 cm across local Y and its bottom is seated
on the floor; the lectern is uniformly scaled to 140 cm height and its bottom is
seated on the chapel slab.

Importer readback is on disk in `Tools/cinematic_dressing/import-report.json`:
CoopersBench `189,990/190,000` LOD0 triangles, ChoirLectern `210,000/210,000`,
both Nanite-enabled with 2048 px base/normal/MR textures. The imported bounds
match the source bounds above; the mount code logs the actual final bounds.

## Placement

All positions below are in the game/sim frame: metres, +Z north, floor heights
as `AshSim` uses them. UE world coordinates in the camera section use centimetres.

### CoopersBench — outdoor north courtyard wall

- location: `x=-8.72 m, z=27.96 m`, floor `0.00 m`
- orientation: yaw `-90°`; long side runs east-west, tool/front face looks south
  into the courtyard.
- final bounds: `1.650 x 1.079 x 1.166 m`
- footprint: `x[-9.545,-7.895]`, `z[27.421,28.500]`
- back face touches the north wall inner face at `z=28.500 m`; it does not
  penetrate the wall.
- west barrel box starts at `x=-7.860`; nearest bench edge is `-7.895`, leaving
  `3.5 cm` clearance. No barrel or existing prop box is overlapped.
- nearest F1 nav nodes: `gh_mid` 2.916 m; `c_s3bot` 5.937 m. This is a
  courtyard wall workbay, not the gatehouse table slot.

### ChoirLectern — chapel, south side of altar

- location: `x=29.50 m, z=14.757 m`, floor `0.45 m`
- orientation: yaw `180°`; open book faces south into the side aisle and the
  back touches the altar south face.
- final bounds: `0.833 x 0.686 x 1.400 m`, top at `1.850 m` (book above the
  1.55 m altar top).
- footprint: `x[29.084,29.916]`, `z[14.414,15.100]`
- back face touches the altar box at `z=15.100 m`; it does not penetrate the
  altar or east wall.
- nearest F1 nav node: `n_alt` 2.300 m. The exact central-aisle goal is not
  moved or blocked.
- no existing altar, pew, brazier, wall or prop box is overlapped.

## Collision path through the fixed step

The props themselves use `NoCollision` for UE physics. The subsystem builds two
padded `Ashen::FCollisionBox` records once after mount and exposes the pointer
through `FRunInput.ExtraPlayerBoxes`. `AshPlayPawn` passes that pointer into
`StepRun -> StepWalk -> MovePlayerCircle`, where it is appended to the existing
`SolidBoxes()` set before `MoveCircle`/`DoorAssist`.

`StepWalk` filters only the optional boxes by the current walker height
(`abs(Box.Y0 - P.Y) <= 0.30 m`), then applies a local 2 cm pad. Existing boxes,
routes, nodes, doors, ghost pathing and all other callers remain unchanged when
the pointer is `nullptr`. The solve happens in the same fixed step before
`TickNightSurvival`, `UpdateGhosts`, and the rest of Day consumption.

## Acceptance cameras

Use a normal player/art camera with the listed FOV. Coordinates are UE world
centimetres; `LookAt` is the target point, not a second camera actor.

### CoopersBench

```text
Location: (-700, -2450, 160) cm
LookAt:   (-872, -2796, 80) cm
Rotation: pitch -11.697°, yaw -116.432°, roll 0°
FOV:      52°
Distance: 394.6 cm
```

Offline collision probe: eye is outside all wall/prop boxes; eye-to-target
line has `0` occluders before the bench; target is the courtyard north-wall
workbay beside the barrel cluster.

### ChoirLectern

```text
Location: (2600, -1200, 175) cm
LookAt:   (2950, -1490, 130) cm
Rotation: pitch -5.654°, yaw -39.644°, roll 0°
FOV:      50°
Distance: 456.8 cm
```

Offline collision probe: eye is outside all wall/prop boxes; eye-to-target
line has `0` occluders before the altar-side lectern.

## Runtime mount contract

The subsystem loads only:

```text
/Game/ThreePlayable/CinematicDressing/SM_CoopersBench.SM_CoopersBench
/Game/ThreePlayable/CinematicDressing/SM_ChoirLectern.SM_ChoirLectern
```

It waits 0.10 s after world begin play so the existing furniture/section
material pass can settle, then logs real source and placed bounds.

Expected log markers:

```text
ASH_COURT_DRESSING_CAMERA
ASH_COURT_DRESSING_MOUNT bench
ASH_COURT_DRESSING_MOUNT lectern
ASH_COURT_DRESSING_OK props=2 ... collision=step_input_box_set
```

If an asset is missing, wrong-axis or has no triangles, the mount logs
`ASH_COURT_DRESSING_SKIPPED` and leaves the level unchanged. The source GLBs are
already staged; the separate importer is the source of the final
`SM_CoopersBench` / `SM_ChoirLectern` packages.

## Small regression test

`Source/AshenWatchTests/Private/AshCourtDressingTests.cpp` adds
`AshenSim.CourtDressing.Collision`. It verifies both furniture boxes stop entry,
parallel south-side bypasses remain byte-for-byte identical to a `nullptr`
input, and a raised lectern box does not block a lower-floor walker.

Standalone collision probe against the generated level data:

```text
bench blocked z=27.0510, bypass x=-8.6400
lectern blocked z=14.0440, bypass x=28.8600
```

Run after building the editor:

```text
Automation RunTests AshenSim.CourtDressing.Collision
```

## Build/run ownership

The two source GLBs and their imported `SM_CoopersBench` / `SM_ChoirLectern`
packages are on disk, and this C++ source has been written to disk only. This
environment did not launch UE or run UBT. The main thread should build
`AshenWatchEditor`, then run the acceptance cameras above in `ThreePlayable`.

Mount expectations:

```text
ASH_COURT_DRESSING_MOUNT bench ... tris=189990 source_cm=(124.10,189.78,134.14)
ASH_COURT_DRESSING_MOUNT lectern ... tris=210000 source_cm=(112.92,93.12,189.92)
ASH_COURT_DRESSING_OK props=2 bench=1 lectern=1 collision=step_input_box_set
```
