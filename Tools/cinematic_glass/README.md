# Chapel cames mask / material tooling

This directory fixes the missing alpha source for the chapel's separate
`landmarks_1` lead-cames mesh. It does not modify runtime code, maps, the
existing glass material, or lighting. The existing `build_glass.py` and
`M_AW_QuarryGlass` path are left untouched.

## Why this exists

The Three source generates a standalone linear alpha mask in
`../ashen-watch/src/render/chapelWindows.ts` lines 175-209. The glTF export
keeps `landmarks_1` as `MASK` with cutoff `0.42`, but that material has only a
base-color factor and no base-color/opacity texture. The exported glTF
therefore makes the whole same-shaped lead panel opaque and covers the glass.

`build_cames.py` re-runs the original formula and writes the missing
256x256 mask as:

```text
R=0, G=source cames mask, B=0, A=255
```

The green channel is deliberate: it is the channel Three consumed through
`alphaMap`. The output is linear, not sRGB.

## Build and verify (offline)

Requirements: Python 3, `numpy`, and `Pillow`.

```bash
python3 Tools/cinematic_glass/build_cames.py
```

Generated files:

- `generated/T_AW_QuarryCames_Mask.png` — 256x256 RGBA import source
- `generated/cames_report.json` — source hash, orientation/atlas checks,
  UV match, and coverage
- `generated/M_AW_QuarryCames.material.json` — material recipe and texture
  import settings

Current verification:

```text
orientation        as_authored (not vertical flip)
base-color corr    0.8277 as-authored vs 0.2846 flipped
rough-G corr       0.7008 as-authored vs 0.2620 flipped
UV layout          2234/2234 cames triangles matched to glass, max UV delta 0
cames geometry     3.0 mm nave-side offset from the glass panel
non-zero mask      9.4223%
coverage >= 0.42   6.8588% (4495 / 65536 pixels; first pass byte 108)
```

The non-zero fraction includes the anti-aliased transition around each came;
it is intentionally larger than the pixels that survive the `0.42` clip.

The orientation is not assumed. The builder compares the generated mask
against both the original `landmarks_2` base-color atlas (dark lead lines) and
packed metallic/roughness atlas (green-channel cames). It also verifies that
the `landmarks_1` cames triangles have the same UV0 centers as the glass
triangles after the 3 mm positional offset. The source image rows and the
generated image rows are therefore kept in the same orientation. Do not flip
the mask relative to those atlases during import (and do not set FlipY unless
the base/rough atlases were flipped by the same pipeline). If a UE import
experiment flips the mask but not the base/rough atlases, use only the
diagnostic `--flip-y` override and re-run the same checks.

## UE texture import

Import the PNG to:

```text
/Game/ThreePlayable/CinematicChapel/Textures/T_AW_QuarryCames_Mask
```

Use these settings:

```text
sRGB                 off
Compression Settings TC_MASKS
Mip Gen Settings     Simple Average (Python TMGS_SIMPLE_AVERAGE; C++ TMGS_SimpleAverage)
Filter               Trilinear (TF_TRILINEAR)
Address X/Y          Wrap
```

The texture path is quality-first: simple-average mip generation, with green
coverage preserved against the `0.42` clip at every mip, and a trilinear
sampler. This removes sub-pixel cames aliasing/shimmer at distance without
letting thin lines fade out or flood into a solid plate as the mip level
changes. The material importer owns the coverage-preserving mip implementation;
the offline builder only declares the policy in the recipe. The generated
texture is already the linear mask; do not apply a gamma conversion.

## UE material

The material recipe is:

```text
asset                /Game/ThreePlayable/CinematicChapel/M_AW_QuarryCames
blend mode           BLEND_MASKED
two sided            true
opacity mask clip    0.42
opacity mask         T_AW_QuarryCames_Mask.G
mip policy           simple average; preserve G >= 0.42 coverage
sampler              trilinear
base color factor    source landmarks_1 factor
metallic             0.44
roughness            0.69
normal               /Game/ThreeOriginal/landmarks/landmarks/Textures/landmarks_texture_4
```

`build_cames_material.py` is the user-owned UE-side import/material path and
does not bind the material or touch a map. It owns the actual
coverage-preserving mip generation and sampler configuration:

```text
# From an existing UE Python/editor session, after importing the PNG:
py Tools/cinematic_glass/build_cames_material.py
```

The material keeps the authored shallow cylinder-glass normal texture and the
source cames metalness/roughness. The cames intentionally use scalar roughness
`0.69`; the packed rough atlas is used by the clear glass, not by the lead
material in `chapelWindows.ts`. The cames are a separate masked mesh; the clear
`M_AW_QuarryGlass` remains translucent. Do not enable the old chapel spot probes
as a substitute for this material. Bind this asset only to the `landmarks_1`
cames slot; do not assign it to the `landmarks_2` glass sheet.

## Optional diagnostic orientation

The default is the validated source orientation. Only if a real UE import
demonstrates that the mask is inverted relative to both the base-color and
packed-roughness atlases:

```bash
python3 Tools/cinematic_glass/build_cames.py --flip-y
```

This writes a `flip_y_override` report; it is not the default and should be
accompanied by a matched UE A/B.
