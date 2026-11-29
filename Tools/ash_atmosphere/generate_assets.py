#!/usr/bin/env python3
"""Bake only the atmosphere textures. Recorded audio has an independent mastering path."""
from __future__ import annotations

import argparse
import json
import math
import random
import struct
import zlib
from pathlib import Path

TAU = math.tau


def write_png_rgba(path: Path, pixels: bytearray, width: int, height: int) -> None:
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * stride:(y + 1) * stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)
    print(f"PNG {path.name} {width}x{height}")


def smoothstep(a: float, b: float, x: float) -> float:
    if a == b:
        return 1.0 if x >= b else 0.0
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def write_glow_png(path: Path, size: int = 128) -> None:
    pixels = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            u = (x + 0.5) / size * 2.0 - 1.0
            v = (y + 0.5) / size * 2.0 - 1.0
            d = min(1.0, math.hypot(u, v))
            alpha = (1.0 - d) ** 2.4
            core = max(0.0, 1.0 - d / 0.22) ** 2.0
            i = (y * size + x) * 4
            pixels[i] = 255
            pixels[i + 1] = 255
            pixels[i + 2] = 255
            pixels[i + 3] = min(255, int(255 * min(1.0, alpha + core * 0.35)))
    write_png_rgba(path, pixels, size, size)


def write_smoke_png(path: Path, size: int = 256) -> None:
    pixels = bytearray(size * size * 4)
    rng = random.Random(77)
    waves = [(1 + rng.random() * 4, 1 + rng.random() * 4, rng.random() * TAU, 0.5 + rng.random() * 0.5) for _ in range(6)]
    for y in range(size):
        for x in range(size):
            u = (x + 0.5) / size * 2.0 - 1.0
            v = (y + 0.5) / size * 2.0 - 1.0
            d = math.hypot(u, v)
            n = 0.0
            for fx, fy, ph, amp in waves:
                n += amp * math.cos(u * fx * 3.0 + ph) * math.cos(v * fy * 3.0 + ph * 1.7)
            n = n / len(waves) * 0.5 + 0.5
            fall = max(0.0, 1.0 - d)
            a = (fall ** 1.8) * (0.45 + 0.55 * n)
            i = (y * size + x) * 4
            shade = 210 + int(45 * n)
            pixels[i] = shade
            pixels[i + 1] = shade
            pixels[i + 2] = shade
            pixels[i + 3] = min(255, int(255 * a))
    write_png_rgba(path, pixels, size, size)


def write_flame_png(path: Path, width: int = 256, height: int = 512) -> None:
    pixels = bytearray(width * height * 4)
    for y in range(height):
        v = 1.0 - (y + 0.5) / height
        for x in range(width):
            u = (x + 0.5) / width
            t = v
            drift = math.sin(t * 8.0 + 0.4) * 0.045 + math.sin(t * 19.0 + 1.7) * 0.018
            xc = u - 0.5 - drift * (1.0 - t)
            width_here = 0.32 * (1.0 - t) + 0.018 * t
            body = 1.0 - smoothstep(width_here * 0.18, width_here, abs(xc))
            vertical = smoothstep(0.0, 0.08, t) * (1.0 - smoothstep(0.74, 1.0, t))
            noise = 0.82 + 0.18 * math.sin(t * 21.0 + u * 12.0) * math.sin(t * 7.0 + 0.7)
            alpha = max(0.0, body * vertical * noise)
            core = max(0.0, 1.0 - abs(xc) / max(1e-4, width_here * 0.38)) * (1.0 - smoothstep(0.28, 0.70, t))
            if t < 0.55:
                k = smoothstep(0.0, 1.0, t / 0.55)
                col = (1.0, 0.30 + 0.36 * k, 0.025 + 0.025 * k)
            else:
                k = smoothstep(0.0, 1.0, (t - 0.55) / 0.45)
                col = (1.0, 0.66 + 0.20 * k, 0.05 + 0.13 * k)
            r = min(255, int(255 * min(1.0, col[0] + core * 0.22)))
            g = min(255, int(255 * min(1.0, col[1] + core * 0.35)))
            b = min(255, int(255 * min(1.0, col[2] + core * 0.32)))
            i = (y * width + x) * 4
            pixels[i] = r
            pixels[i + 1] = g
            pixels[i + 2] = b
            pixels[i + 3] = min(255, int(255 * min(1.0, alpha)))
    write_png_rgba(path, pixels, width, height)


def write_star_png(path: Path, width: int = 2048, height: int = 1024) -> None:
    rng = random.Random(0xA57E)
    pixels = bytearray(width * height * 4)

    def blend(x: int, y: int, r: float, g: float, b: float, a: float) -> None:
        if x < 0 or x >= width or y < 0 or y >= height or a <= 0.0:
            return
        i = (y * width + x) * 4
        inv = 1.0 - min(1.0, a)
        pixels[i] = min(255, int(pixels[i] * inv + r))
        pixels[i + 1] = min(255, int(pixels[i + 1] * inv + g))
        pixels[i + 2] = min(255, int(pixels[i + 2] * inv + b))
        pixels[i + 3] = min(255, int(pixels[i + 3] + 255 * a))

    # A very restrained Milky-Way band; the material's scalar still decides visibility.
    for _ in range(18000):
        x = rng.randrange(width)
        band = height * (0.53 + 0.08 * math.sin(TAU * x / width))
        y = int(rng.gauss(band, height * 0.09))
        if 0 <= y < height:
            blend(x, y, 7, 9, 14, rng.uniform(0.002, 0.008))

    for _ in range(3600):
        x = rng.randrange(width)
        y = rng.randrange(height)
        temp = rng.random()
        r = 165 + int(70 * temp)
        g = 180 + int(55 * temp)
        b = 210 + int(40 * temp)
        power = rng.random() ** 3.2
        radius = 0.35 + 1.55 * power
        alpha = 0.12 + 0.88 * power
        span = 2 if radius < 1.0 else 3
        for dy in range(-span, span + 1):
            for dx in range(-span, span + 1):
                d2 = (dx * dx + dy * dy) / max(0.08, radius * radius)
                a = alpha * math.exp(-d2 * 1.8)
                blend(x + dx, y + dy, r, g, b, a)
        if power > 0.78:
            for d in range(-3, 4):
                q = max(0.0, 0.18 - abs(d) * 0.04)
                blend(x + d, y, r, g, b, q)
                blend(x, y + d, r, g, b, q)

    write_png_rgba(path, pixels, width, height)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=str(Path(__file__).resolve().parent / "generated"))
    args = parser.parse_args()
    root = Path(args.out).resolve()
    texture_dir = root / 'Textures'
    texture_dir.mkdir(parents=True, exist_ok=True)
    write_star_png(texture_dir / "T_AshAtmosphereStars.png")
    write_smoke_png(texture_dir / "T_AshAtmosphereSmoke.png")
    write_glow_png(texture_dir / "T_AshAtmosphereGlow.png")
    write_flame_png(texture_dir / "T_AshAtmosphereFlame.png")
    manifest = {
        "textures": [
            "Textures/T_AshAtmosphereStars.png",
            "Textures/T_AshAtmosphereSmoke.png",
            "Textures/T_AshAtmosphereGlow.png",
            "Textures/T_AshAtmosphereFlame.png",
        ],
        "materials": [
            "M_AshAtmosphereStarDome",
            "M_AshAtmosphereFlame",
            "M_AshAtmosphereSmoke",
            "M_AshAtmosphereGlow",
        ],
    }
    (root / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n")
    print(f"MANIFEST {root / 'manifest.json'}")


if __name__ == "__main__":
    main()
