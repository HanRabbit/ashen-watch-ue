# Chapel daylight probe / implementation notes

本目录只记录离线 GLB 诊断；`AshChapelDaylight.*` 是运行时自包含挂载点，不修改现有
`AAshAtmosphereDirector`、地图或后处理。

## Selected actual openings

`inspect_chapel_windows.py` reads the authored `landmarks_2` BLEND glass primitive from
`SourceArt/three/landmarks.glb`, groups coincident-position connected components, and
writes the geometry/angle evidence to `windows.json`.

```text
WestGreat   513 tris  UE center (1338.54, -1650.00, 1088.90) cm  normal (-1,0,0)
WestLancet   37 tris  UE center (1333.33, -1282.00,  911.49) cm  normal (-1,0,0)
```

Both are actual west-wall glass components. The weather-side normals are west (-X).
Other wall openings are not claimed as direct apertures here; the current nave review
faces away from this west wall, so that shot is not evidence of these panes transmitting.

## Offline evidence

`windows.json` records the exact GLB bounds, wall-side clearance, sun-gate angles and
the two fixed review views. The selected openings are physically large enough to matter:

```text
WestGreat    3.732 m wide x 5.819 m high, 513 tris, 12 glass pieces
WestLancet   0.783 m wide x 2.286 m high,  37 tris,  1 glass piece
```

The local stone sample's nave face is `x=1354.80 cm`; the glass planes are at
`x=1338.54 cm` and `x=1333.33 cm`. The comparison emitters are therefore placed at
`x=1374.54 cm` and `x=1369.33 cm`, clear of both the wall and the 8 cm source radius.

The source material is `landmarks_2`, `alphaMode=BLEND`, with a 256 x 256 embedded
base-color PNG whose alpha is uniformly 255 (`min=max=255`, one unique value). The
offline package string audit also sees `MI_Default_Blend_DS` and `BLEND_Translucent` on
the imported instance, but that does not prove visible transmission; the live UE parent
graph still needs the planned read-only material A/B. `probe_glass_binding.py` is the
live-UE hook for parent/override/texture bindings; it was not executed in this offline
evidence pass.

Sun-gate evidence from the current `AshAtmosphereTypes.cpp` keys:

```text
key       angle to west normal   sun elevation   west dot   spot gate
Morning   39.14 deg              31.14 deg       +0.776     1.10
Day       54.03 deg              43.52 deg       +0.587     0.90
Dusk      155.74 deg             13.17 deg       -0.912     0.00
Night     142.79 deg             27.68 deg       -0.796     0.00
```

Only morning/day can justify west-window transmission. Dusk and night are backlit and
are held at zero. In the supplied review coordinates, both west openings are outside the
`nave` horizontal FOV (`124.6/160.0 deg` off forward vs 40.5 deg half-FOV); the `nave`
view is on the nave side but faces away from this west wall. In the `chapel` view,
`WestGreat` is horizontally near center (`0.35 deg`) but its full 3-D angle is
`56.8 deg`, while `WestLancet` is `41.1 deg` horizontally versus the 37 deg half-FOV.
The high windows visible in `nave.png` are therefore separate openings; these spots are
interior comparison fill, not a claim that the two west panes are visible in that shot.

## Runtime (comparison only)

The helper is **disabled by default** and must not be left on for final lighting. It is
kept only for an A/B against the real local glass material. Call from an experiment
owner (do not edit the director):

```cpp
if (auto* Probe = AAshChapelDaylight::EnsureForWorld(GetWorld()))
{
    Probe->bEnable = true; // opt-in A/B only
}
```

`EnsureForWorld` itself spawns an `RF_Transient` actor with `bEnable == false`; it only
activates in a map name containing `ThreePlayable`. Disable or omit the probe for the
final pass, and use the real translucent-window result when it has enough daylight.
When explicitly enabled, it drives two movable, shadowed spot lights on the nave-side
face of the selected west openings. Each emitter sits just inside the real aperture and
points into the nave:

- one broad `WestGreat` spot: 50° outer / 24° inner, 1200 cm attenuation;
- one narrow `WestLancet` spot: 34° outer / 15° inner, 800 cm attenuation.

The spots originate 36 cm inside the glass plane, beyond the stone's nave face and
inside the chapel, while never crossing the exterior wall. This offset is independent
of sun angle, so a low sun cannot pull a light back into stone.
They have no volumetric scattering, no cast volumetric shadow, no global illumination,
no indirect lighting, and no post-process/exposure change. Existing static-mesh
shadowing occludes columns and furniture; the imported glass/tracery is the authored
aperture context, not a claimed transmissive material.

The source material is authored as `landmarks_2` `alphaMode: BLEND`; its embedded
256x256 base-color texture has alpha uniformly 255. The current UE package string audit
shows the instance parent candidate `/InterchangeAssets/gltf/MaterialInstances/MI_Default_Blend_DS`
and blend-mode candidate `BLEND_Translucent`. That is not proof that the final local
material transmits visible light: the opaque alpha values still need the planned local
material A/B. If that A/B shows clear transmission, use the real window/daylight and do
not enable these spots.

Sun gating is read-only from `AAshAtmosphereDirector::GetCurrentSkyKey()`:

```text
dot(window outward west, sunDirection)
sun elevation
star intensity (night off)
sun intensity and key presence
```

The spot direction is the incoming sunlight direction (`-SunDirection`), while the
spot origin is offset along the wall's inward normal onto the nave side of the aperture.
Backlit/night phases set both lights invisible and zero intensity.

If the director is not present yet, the actor retries on its 0.1 s tick. Mounting twice
returns the existing transient actor.
