# Staged cinematic scan surfaces

These files are CC0 Poly Haven scans staged from the sibling Web project
`ashen-watch/public/textures/`. They are source art only; the Unreal generator
imports scene-local copies and never overwrites the existing
`Content/Textures` packages.

- `*_diff.jpg`: sRGB base colour
- `*_nor.jpg`: authored OpenGL-convention tangent-space normal
- `*_arm.png`: R=AO, G=roughness, B=metallic (zero)

`manifest.json` is deterministic and records source hashes, dimensions, licence
and normal convention. Rebuild/check the staging with:

```bash
python3 Tools/cinematic_surfaces/prepare_textures.py
python3 Tools/cinematic_surfaces/prepare_textures.py --check
```
