# WatchLantern offline inspection

This directory is read-only with respect to the WatchLantern source and the
rest of the project. It does not start Unreal, modify the gait, lighting,
runtime, map, or generic importer, and it never calls Hyper3D generation.

## Target

Expected source:

```text
SourceArt/cinematic_dressing/WatchLantern.glb
```

The Hyper3D task is `f7db6f87-567f-4fb8-9a6b-d3d80336736a`. The local GLB is
present; the current source is 18,862,220 bytes with SHA-256
`c65e0eee6455fdb8e78dabf08218b49b197dfbcb5427415bfd4e86548cd98a31`.

## Run

```bash
python3 Tools/cinematic_lantern/inspect_lantern.py
```

Outputs:

- `generated/WatchLantern.inspect.json` — GLB hashes, UE/glTF bounds, material
  alpha/transmission/PBR roles, primitive UV/tangent data, topology components,
  candidate handle and light-source bounds, and a conservative shell probe.
- `generated/WatchLantern.front.png`
- `generated/WatchLantern.side.png`
- `generated/WatchLantern.top.png`
- `generated/WatchLantern.section.png`

The renders are CPU triangle-center/edge evidence at a fixed orthographic
scale. They are for shape inspection only, not a shipping render. `front` and
`side` are y-up corrected; the section is through the model's center Z plane.

Use `--no-render` for metadata-only work. The inspector never writes to the
source GLB directory.

## Measured result

Native glTF bounds are approximately `0.661 x 1.899 x 0.671 m`; in UE that is
`66.111 x 67.143 x 189.925 cm` (X/Y/Z), with the model pivot near
`(0.00185, 0.00080, 0.00053) m`. The existing character presentation target is
`LanternTargetHeightCm = 32.0`; use uniform UE scale:

```text
32.0 / 189.9253 = 0.1684872938
```

This is the scale for the full silhouette including the carry bail. The
measured top-band hand grip (not the bounding-box center) is:

```text
glTF local m     (-0.00234,  0.94484,  0.01160)
UE raw cm        (-0.23388,  1.16006, 94.48430)
normalized cm    (-0.07055,  0.18193, -0.08947)
```

The `normalized cm` value is for the existing bottom at `-32 cm` / top at `0 cm`
`NormalizeStaticMesh` convention. The small negative Z is the difference
between the 1 cm top-band center and the absolute bail apex.
If you instead scale the raw pivot-relative mesh uniformly without the
bottom/top normalization, the same grip point is
`(-0.03941, 0.19546, 15.91940) cm`.

The central disconnected wick/candle part is 3,388 triangles, not a glass
panel. Its exact wick tip and recommended point-light location are:

```text
wick tip glTF m       (-0.04625, -0.35054, -0.02470)
flame center glTF m   (-0.04651, -0.35468, -0.02636)
UE raw cm             (-4.65057, -2.63555, -35.46776)
normalized cm         (-0.81470, -0.45758, -21.98474)
```

Use the flame-center coordinate as the local light origin; the exact wick tip
is given above for an emitter offset. The mesh has no emissive material, so
these are geometry-derived coordinates, not a baked emissive binding.
Raw-pivot uniform scaling gives `(-0.78356, -0.44406, -5.97587) cm` for the
flame-center point.

## Shell / fake glass decision

There is no fake-glass submesh to split:

- one material, `model`, `alphaMode=OPAQUE`, transmission `0`, metallic `1`,
  roughness `1`;
- 2048 x 2048 base/normal/metallic-roughness atlases, with alpha uniformly
  `255`;
- four connected components: main body/handle, central wick, and two small
  side fittings;
- no material or component named/flagged glass.

A 128-direction probe from 2 cm above the wick, excluding the wick component,
has `69` open directions and `59` blocked by the real opaque frame/roof/base.
The front/side renders show the open cage gaps. This is an open lantern, not a
solid glass shell. Therefore **no derived GLB or new material split is made**;
the existing PBR source can be imported as one opaque mesh.

## Decision summary

- the native glTF bounds and concrete UE uniform scale;
- a model-relative handle grip point from the actual handle component;
- a wick/light-source point derived from the real flame/wick geometry, with a
  cavity-center fallback only when no authored emitter exists;
- whether an opaque or solid glass-like component encloses the light source;
- if an actual fake-glass shell is present, a separately switchable
  emissive/transmissive submaterial or a minimal derived GLB with a real gap.

No derived GLB or submaterial is created because
the actual source geometry does not contain an opaque fake-glass shell.
