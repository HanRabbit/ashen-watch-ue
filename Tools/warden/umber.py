"""Piece-dye the unique PBR atlas. No changes to world lighting, grade or normal maps."""

import numpy as np


def dye_umber(rgb, orm, veil):
    # sRGB dye palette: keep luminance variation in each yarn and around the weathered seams.
    x = [0, 28, 55, 80, 110, 145, 185, 220, 255]
    palette = np.array(
        [
            [7, 5, 4],
            [24, 16, 12],
            [43, 27, 18],
            [59, 37, 24],
            [71, 44, 28],
            [84, 55, 36],
            [105, 72, 49],
            [134, 98, 73],
            [166, 132, 106],
        ]
    )
    for start in range(0, len(rgb), 128):
        s = slice(start, start + 128)
        c = rgb[s].astype(np.float32)
        m = orm[s].astype(np.float32)
        l = c @ np.array([0.24, 0.64, 0.12])
        wool = np.stack([np.interp(l, x, palette[:, j]) for j in range(3)], axis=-1)
        hide = np.clip((c[..., 0] - c[..., 2] - 6) / 20, 0, 1)[..., None]
        dyed = wool * (1 - hide) + np.minimum(c * [0.74, 0.65, 0.57], 255) * hide
        metal = np.clip((m[..., 2] - 95) / 75, 0, 1)[..., None]
        dyed = dyed * (1 - metal) + c * 0.82 * metal
        # Only the opaque middle of the charcoal face insert is reserved. The outer
        # transition MUST still take dye: a boolean mask here leaves a blue bib under the chin.
        keep = np.clip((veil[s, :, None] - 0.28) / 0.68, 0, 1)
        rgb[s] = (c * keep + dyed * (1 - keep)).round().clip(0, 255).astype("uint8")
