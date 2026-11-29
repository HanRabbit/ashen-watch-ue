#!/usr/bin/env python3
"""Generate one soft, self-authored corrosion mask for the morning bell.

The texture is a neutral grayscale mask.  It is sampled through the existing
UV0 in the UE material and softened again with native SmoothStep nodes, so it
cannot produce hard patches or require Custom HLSL.
"""
from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Tools' / 'morning_bell' / 'generated' / 'textures'
OUT.mkdir(parents=True, exist_ok=True)
TARGET = OUT / 'T_AshMorningBell_CorrosionMask.png'
SIZE = 512
RNG = np.random.default_rng(20261129)


def soft_field(cells: int, weight: float, blur_radius: float) -> np.ndarray:
    """Low-frequency noise upscaled to a soft, anisotropic field."""
    low = RNG.random((max(2, cells * 2), max(2, cells)))
    image = Image.fromarray(np.uint8(np.clip(low, 0.0, 1.0) * 255.0))
    image = image.resize((SIZE, SIZE), Image.Resampling.BICUBIC)
    image = image.filter(ImageFilter.GaussianBlur(blur_radius))
    return np.asarray(image, dtype=np.float32) / 255.0 * weight


def main() -> None:
    field = np.zeros((SIZE, SIZE), dtype=np.float32)
    for cells, weight, blur in ((3, 0.52, 20.0), (6, 0.31, 11.0), (12, 0.17, 5.0)):
        field += soft_field(cells, weight, blur)

    # A slow vertical component suggests mineral runs rather than speckling.
    drip = RNG.random((32, 16))
    drip_image = Image.fromarray(np.uint8(drip * 255.0)).resize((SIZE, SIZE), Image.Resampling.BICUBIC)
    drip_image = drip_image.filter(ImageFilter.GaussianBlur(12.0))
    drip_field = np.asarray(drip_image, dtype=np.float32) / 255.0
    field = field * 0.78 + drip_field * 0.22

    field = (field - field.min()) / max(1e-6, field.max() - field.min())
    # Soft broad islands: dark regions survive, open bronze remains dominant.
    field = 0.50 + (field - 0.50) * 1.18
    field = np.clip(field, 0.0, 1.0)
    field = field ** 1.16
    Image.fromarray(np.uint8(field * 255.0)).save(TARGET)
    print(f'ASH_MORNING_BELL_CORROSION_TEXTURE_OK {TARGET} {SIZE}x{SIZE}')


if __name__ == '__main__':
    main()
