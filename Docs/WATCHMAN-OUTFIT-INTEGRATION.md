# Watchman Outfit: live Web geometry → UE

This work is limited to the watchman hood, mantle and cloak. It does not edit
`AshCharactersPresentationComponent.*`, any map, or the in-progress gait work.
The UE runtime driver is an independent component:

- `Source/AshenWatch/Public/AshWatchmanOutfitComponent.h`
- `Source/AshenWatch/Private/AshWatchmanOutfitComponent.cpp`

## Provenance

The three GLBs are captured from the **live Three.js `PlayerModel.asset` anchors**,
not rebuilt from measurements by hand. The capture source is the clean Web commit:

- Commit: `a7de377916c5c39f15acfefe524a07599197eacd`
- Source: `src/render/characters.ts`, `src/render/characterAssets.ts`
- Clean-for-outfit: yes
- Runtime: Metal ANGLE, real browser scene

The source hashes, runtime anchors, exact material values, per-mesh geometry
parameters and output hashes are recorded in:

- `SourceArt/characters/watchman_outfit/watchman_outfit.json`
- `SourceArt/characters/watchman_outfit/blender_verification.json`

Capture/rebuild command (Web checkout):

```sh
AW_URL=http://127.0.0.1:4181/ \
  node tools/export-ue-watchman-outfit.mjs \
  /Users/han/Projects/Software/JavaScript/ashen-watch-ue/SourceArt/characters/watchman_outfit
```

The exporter refuses dirty outfit source files unless
`AW_OUTFIT_ALLOW_DIRTY=1` is explicitly set. Two consecutive clean captures
produced byte-identical GLBs.

## What the Web outfit actually is

The Web renderer adds three cloth groups under bone-aligned meter anchors:

| Part | Web source | Actual construction | Tris |
| --- | --- | --- | ---: |
| Hood | `buildHood` | sphere shell + open cowl + brow torus + dark face void | 1,400 |
| Mantle | `makeCloakOutfit` | lathe shoulder cape + leather collar | 576 |
| Cloak | `makeCloakOutfit` | open-front cylinder, 44 radial × 16 height segments; 0.55 m long; not a simulated cloth | 1,408 |

The cloak is the long, heavy, open-front work cloak. It is attached at the chest,
not at the waist. At the captured idle it spans world Y `0.744 … 1.343 m` and is
the panel that visibly hangs behind the legs. The Web screenshot pair demonstrates
that exact contribution:

- `Docs/verification/watchman-outfit-web-side.png`
- `Docs/verification/watchman-no-cloak-web-side.png`

The Web belt is a fourth group and is not part of this three-piece export.

## Anchors and UE placement

The imported Hunter bone names are `mixamorig_Head_06` and
`mixamorig_Spine2_04`. The component defaults to those exact names and falls back
to a case-insensitive `Head_` / `Spine2` search.

| Item | Web bone | Anchor |
| --- | --- | --- |
| Hood | `Head_` | bone origin; no extra translation |
| Mantle | `Spine2` | bone origin; its authored +2 cm shoulder lift is baked into the mesh |
| Cloak | `Spine2` | pivot offset `(0, +0.025, +0.021) m` in Web actor axes |

After the fixed +X-forward conversion, the cloak pivot offset is:

```text
UE actor cm = (-2.1, 0.0, 2.5)
```

The anchor rotation is not the bone-local rotation. It matches the Web
`meterAnchor`: the garment frame is aligned to `WatchmanVisualRoot` at bind time,
then keeps that fixed relative offset while following the animated bone. The
component compensates for bone scale automatically.

Validated UE-local mesh bounds (metres, `+X` forward, `+Y` right, `+Z` up):

| Part | Min | Max | Size |
| --- | --- | --- | --- |
| Hood | `(-0.3201, -0.2232, -0.2000)` | `(0.2425, 0.2206, 0.3094)` | `(0.5626, 0.4438, 0.5093)` |
| Mantle | `(-0.3000, -0.3000, -0.2880)` | `(0.3000, 0.3000, 0.1520)` | `(0.6000, 0.6000, 0.4400)` |
| Cloak | `(-0.3735, -0.2939, -0.5986)` | `(-0.0168, 0.2812, 0.0000)` | `(0.3568, 0.5751, 0.5986)` |

The cloak extends behind the body in local `-X`, matching its chest pivot.

## Colour and material truth

The cloth source is `#8a8074` (`LinearColor 0.254152, 0.215861, 0.174647`),
roughness `0.98`, metalness `0`, two-sided, normal scale `0.48`, fabric UV repeat
`2.5 × 2.5`. Multiplying that tint by the actual Fabric030 scan produces a mean
linear albedo near `#2e2522`; the authored effective target is Bible cloth
`#2f2a26`. It should read as a near-black warm charcoal, not pure black.

The Web material adds the following evidence-backed weathering terms:

- macro colour noise: `0.66…1.34` and `0.8…1.2` multiplicative layers;
- hem mud: linear `(0.023, 0.019, 0.014)`, target `#2b2620`, up to 70%;
- frayed edge warm brown: linear `(0.16, 0.12, 0.08)`, up to 40%;
- shoulder wear only reduces roughness, floor-clamped to `0.84…1.0`.

Trim values:

- leather effective target `#4a3a2c`, roughness `0.82`, normal scale `0.7`;
- hood void `#0d0b09`, roughness `1.0`.

The independent import script builds these values into
`M_AW_WatchmanClothRuntime`, including the Web vertex-shader hem flutter and the
same noise functions. Leather and void are separate constant materials.

Texture-space handling is explicit:

- UE `SAMPLERTYPE_NORMAL` already yields tangent-space `-1..1`. The `0.48` normal
  scale is applied directly to XY in that space, then normalized. There is no
  additional `*2-1` or `*0.5+0.5` round trip.
- The Web roughness map was authored as linear data (`NoColorSpace`). The script
  makes a dedicated `T_AW_WatchmanClothRoughLinear` copy with `sRGB=false` and
  `TC_MASKS`, then samples it as `SAMPLERTYPE_MASKS`. It does not treat
  sRGB-decoded display values as roughness.
- The three-layer cloth noise hash/interpolation lives in local HLSL struct
  `FAWClothNoise`; CustomExpression bodies call it through `AWNoise.cwNoise(...)`.
  This avoids Metal rejecting nested free-function definitions.

## Cloak swing parameters

Pivot target, exactly from `PlayerModel.update`:

```text
pitch = 0.02
      - max(0, forwardMps) * 0.063
      - runBlend * 0.12
      - forwardAccelMps2 * 0.009

roll  = -lateralMps * 0.055
      - lateralAccelMps2 * 0.009
      + turnRateRadPerSec * 0.023
```

The pivot is a damped hanging angle, not a simple lerp:

```text
omega = 10
decay = 6
```

Material hem sway:

```text
swayTarget = activity01 * 0.44 + abs(turnRateRadPerSec) * 0.055
swayAlpha  = 1 - exp(-5 * dt)
```

The Web vertex flutter is retained in UE local coordinates. With
`Wx=Uy, Wy=Uz, Wz=-Ux`:

```text
hem = (1 - smoothstep(-0.31, -0.08, Uz))²
dx  = sin(time*3.1 + Uz*6 - Ux*3) * 0.019 * (0.12 + sway) * hem
dz  = cos(time*2.4 + Uy*5)          * 0.023 * (0.12 + sway) * hem
WPO = (-dz, dx, 0)
```

All source lengths there are metres; the UE material converts its local
centimetres to metres before evaluating and returns centimetres for WPO.

## Integration points (owned by the presentation integrator)

Do not add this to the map. Attach one component under the existing
`WatchmanVisualRoot` and feed it after the skeletal mesh has a stable animated
pose:

```cpp
Outfit->InitializeForWatchman(WatchmanMesh, WatchmanVisualRoot);

FAshWatchmanOutfitMotion Motion;
Motion.ForwardSpeedMps = Pace.Forward;
Motion.LateralSpeedMps = Pace.Lateral;
Motion.ForwardAccelerationMps2 = Pace.AccelForward;
Motion.LateralAccelerationMps2 = Pace.AccelLateral;
Motion.TurnRateRadPerSec = Pace.Turn;
Motion.RunBlend = Pace.Run;
Motion.Activity01 = Pace.Activity;
Outfit->TickOutfit(DeltaSeconds, Motion);
```

The exact Web `WatchmanPace` field mapping is:

| Web `WatchmanPace` | UE struct field |
| --- | --- |
| `forward` | `ForwardSpeedMps` |
| `lateral` | `LateralSpeedMps` |
| `accelForward` | `ForwardAccelerationMps2` |
| `accelLateral` | `LateralAccelerationMps2` |
| `turn` | `TurnRateRadPerSec` |
| `run` | `RunBlend` |
| `activity` | `Activity01` |

If the integration code is initialized during a half-evaluated pose, call
`ResetAnchors()` after the first stable idle frame. Tie
`SetOutfitVisible(false)` to the existing `bShowWatchmanOutfit` /
visibility rules when integrating.

Runtime-created components are owned by the actor and explicitly registered in
`OnRegister`/`EnsureOwnedComponentsRegistered`; they are not nested default
subobjects whose world registration could be skipped. Anchor scale compensation
is applied with `SetRelativeScale3D(DesiredWorldScale / BoneWorldScale)`, exactly
once. Re-registration is handled symmetrically.

The component expects the imported assets at:

```text
/Game/ThreePlayable/Characters/WatchmanOutfit/StaticMeshes/
  SM_AW_WatchmanHoodRuntime
  SM_AW_WatchmanMantleRuntime
  SM_AW_WatchmanCloakRuntime
```

## Pending coordinated commandlet

The source GLBs are ready now. The UE assets have **not** been imported in this
turn, and no UE process or build has been launched. The import/material creation
step needs a coordinated `UnrealEditor-Cmd` slot:

```sh
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject" \
  -run=pythonscript \
  -script="/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/ue/import_watchman_outfit.py" \
  -unattended -NullRHI
```

The script verifies the manifest hashes before importing, never loads or saves a
map, and writes only under `/Game/ThreePlayable/Characters/WatchmanOutfit` plus
`Saved/WatchmanOutfitImport.json`. Use
`AW_WATCHMAN_OUTFIT_VERIFY=1` for a read-only verification pass. To rebuild only
the material graph after a material fix, set
`AW_WATCHMAN_OUTFIT_REBUILD_MATERIALS=1`; this reuses the imported GLBs.

Independent Blender validation already passes:

```sh
"/Applications/Blender.app/Contents/MacOS/Blender" -b \
  --python Tools/ue/validate_watchman_outfit_blender.py
```
