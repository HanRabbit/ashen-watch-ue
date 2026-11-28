#!/usr/bin/env python3
"""Generate the source-faithful Ash film LUTs and grain texture.

The Three.js game generates a 32^3 display-space LUT at runtime in
src/render/post/grade.ts. Unreal's built-in legacy LDR ColorGradingLUT sampler
is a 16-slice (16^3) 2D atlas in UE 5.8, so this tool emits both:

* LUT32: an audit/reference atlas containing the original 32^3 samples.
* LUT16: the same source formula sampled on Unreal's 16^3 hardware grid.

No map is loaded or saved. No downloaded LUT is used.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import struct
import zlib
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent
UE_ROOT = ROOT.parents[1]
DEFAULT_SOURCE_ROOT = UE_ROOT.parent / "ashen-watch"
GENERATED = ROOT / "generated"

PHASES = ("Morning", "Day", "Dusk", "Night")
LUT32_SIZE = 32
LUT16_SIZE = 16
GRAIN_SIZE = 256

# Values copied from src/render/skyLightingRig.ts RIGS.  The source check below
# re-reads the TS presets when the sibling checkout is available, so a drift is
# reported rather than silently baking stale numbers.
PRESETS: dict[str, dict[str, Any]] = {
    "Morning": {
        "bloom": 0.12,
        "vignette": 0.50,
        "grain": 0.020,
        "sat": 0.92,
        "contrast": 1.06,
        "tintS": 0x14202C,
        "tintH": 0xFFE8C8,
        "stars": 0.00,
    },
    "Day": {
        "bloom": 0.10,
        "vignette": 0.46,
        "grain": 0.014,
        "sat": 0.83,
        "contrast": 1.09,
        "tintS": 0x2A3640,
        "tintH": 0xFFF0D8,
        "stars": 0.00,
    },
    "Dusk": {
        "bloom": 0.25,
        "vignette": 0.62,
        "grain": 0.022,
        "sat": 0.90,
        "contrast": 1.08,
        "tintS": 0x182030,
        "tintH": 0xFFB070,
        "stars": 0.18,
    },
    "Night": {
        "bloom": 0.19,
        "vignette": 0.55,
        "grain": 0.019,
        "sat": 0.89,
        "contrast": 1.05,
        "tintS": 0x24364C,
        "tintH": 0xFFB25E,
        "stars": 1.00,
    },
}

# Exact source budgets from view.ts, pipeline.ts, wetReflectionTrace.ts,
# shadowVolume.ts, skyKey.ts, and lowTierBudget.ts.
QUALITY: dict[str, dict[str, Any]] = {
    "Cinematic": {
        "postProcessChain": True,
        "screenSpaceReflections": True,
        "ssrResolutionScale": 0.5,
        "ssrGlossySteps": 44,
        "ssrRoughSteps": 24,
        "ssrMaxStride": 12,
        "ssrRefineSteps": 6,
        "ssrMaxDistanceMetres": 8.0,
        "ssrThicknessMetres": 0.08,
        "ssrOpacityDay": 0.12,
        "ssrOpacityNight": 0.32,
        "ssrFresnel": True,
        "ssrDistanceAttenuation": True,
        "ssrBlur": True,
        "gtaoMainSamples": 16,
        "gtaoDenoiseSamples": 8,
        "gtaoBlendIntensity": 0.82,
        "gtaoRadiusMetres": 0.36,
        "gtaoScale": 1.25,
        "volumeRaySteps": 32,
        "volumeResolutionDivisor": 2,
        "volumeMomentShadowTaps": True,
        "keyShadowMapResolution": 2048,
        "keyShadowMoments": True,
        "bloomResolutionScale": 1.0,
        "bloomMipLevels": 5,
        "displayLongEdgeLimit": 0,
        "displayShortEdgeLimit": 0,
        "displayPixelRatioLimit": 0.0,
        "settledShadowRefreshHz": 0,
    },
    "High": {
        "postProcessChain": True,
        "screenSpaceReflections": False,
        "ssrResolutionScale": 0.0,
        "ssrGlossySteps": 0,
        "ssrRoughSteps": 0,
        "ssrMaxStride": 0,
        "ssrRefineSteps": 0,
        "ssrMaxDistanceMetres": 0.0,
        "ssrThicknessMetres": 0.0,
        "ssrOpacityDay": 0.0,
        "ssrOpacityNight": 0.0,
        "ssrFresnel": False,
        "ssrDistanceAttenuation": False,
        "ssrBlur": False,
        "gtaoMainSamples": 12,
        "gtaoDenoiseSamples": 6,
        "gtaoBlendIntensity": 0.82,
        "gtaoRadiusMetres": 0.36,
        "gtaoScale": 1.25,
        "volumeRaySteps": 18,
        "volumeResolutionDivisor": 3,
        "volumeMomentShadowTaps": False,
        "keyShadowMapResolution": 2048,
        "keyShadowMoments": False,
        "bloomResolutionScale": 0.64,
        "bloomMipLevels": 5,
        "displayLongEdgeLimit": 0,
        "displayShortEdgeLimit": 0,
        "displayPixelRatioLimit": 1.5,
        "settledShadowRefreshHz": 0,
    },
    "Low": {
        "postProcessChain": False,
        "screenSpaceReflections": False,
        "ssrResolutionScale": 0.0,
        "ssrGlossySteps": 0,
        "ssrRoughSteps": 0,
        "ssrMaxStride": 0,
        "ssrRefineSteps": 0,
        "ssrMaxDistanceMetres": 0.0,
        "ssrThicknessMetres": 0.0,
        "ssrOpacityDay": 0.0,
        "ssrOpacityNight": 0.0,
        "ssrFresnel": False,
        "ssrDistanceAttenuation": False,
        "ssrBlur": False,
        "gtaoMainSamples": 0,
        "gtaoDenoiseSamples": 0,
        "gtaoBlendIntensity": 0.0,
        "gtaoRadiusMetres": 0.0,
        "gtaoScale": 0.0,
        "volumeRaySteps": 0,
        "volumeResolutionDivisor": 0,
        "volumeMomentShadowTaps": False,
        "keyShadowMapResolution": 1024,
        "keyShadowMoments": False,
        "bloomResolutionScale": 0.0,
        "bloomMipLevels": 0,
        "displayLongEdgeLimit": 960,
        "displayShortEdgeLimit": 540,
        "displayPixelRatioLimit": 1.0,
        "settledShadowRefreshHz": 5,
    },
}

# FilmBloomPass constructor: strength is overridden by the phase rig; radius
# and threshold are fixed. The high-pass shader also masks to warm emitters.
BLOOM_RADIUS = 0.30
BLOOM_THRESHOLD = 1.10
BLOOM_WARM_MASK_START = 0.10
BLOOM_WARM_MASK_END = 0.43


def clamp01(value: float) -> float:
    return max(0.0, min(1.0, value))


def rgb(hex_value: int) -> tuple[float, float, float]:
    return (
        ((hex_value >> 16) & 255) / 255.0,
        ((hex_value >> 8) & 255) / 255.0,
        (hex_value & 255) / 255.0,
    )


def srgb_to_linear(value: float) -> float:
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def linear_to_srgb(value: float) -> float:
    value = clamp01(value)
    return value * 12.92 if value <= 0.0031308 else 1.055 * (value ** (1.0 / 2.4)) - 0.055


def blend_tint(hex_a: int, hex_b: int, t: float) -> tuple[float, float, float]:
    a = rgb(hex_a)
    b = rgb(hex_b)
    mixed = [
        linear_to_srgb(
            srgb_to_linear(a[i]) * (1.0 - t) + srgb_to_linear(b[i]) * t
        )
        for i in range(3)
    ]
    return (mixed[0], mixed[1], mixed[2])


def grade_pixel(rgb_in: tuple[float, float, float], preset: dict[str, Any]) -> tuple[float, float, float]:
    """Exact JS formula from src/render/post/grade.ts fillLUT()."""
    r, g, b = rgb_in
    luma = 0.299 * r + 0.587 * g + 0.114 * b
    contrast = float(preset["contrast"])
    saturation = float(preset["sat"])
    mid = luma + (contrast - 1.0) * (2.0 * luma - 1.0) * luma * (1.0 - luma) * 2.0

    sr, sg, sb = rgb(int(preset["tintS"]))
    hr, hg, hb = rgb(int(preset["tintH"]))
    s_gray = 0.299 * sr + 0.587 * sg + 0.114 * sb
    h_gray = 0.299 * hr + 0.587 * hg + 0.114 * hb

    chroma = max(r, g, b) - min(r, g, b)
    tint_weight = 1.0 - 0.75 * min(1.0, chroma * 3.0)
    shadow_weight = luma * (1.0 - luma) * (1.0 - luma) * 0.34 * tint_weight
    highlight_weight = luma * luma * (1.0 - luma) * (0.12 + 0.12 * luma) * tint_weight
    sat = saturation + (1.0 - saturation) * 0.38 * min(1.0, chroma * 2.0)

    out = (
        mid + (r - luma) * sat + (sr - s_gray) * shadow_weight + (hr - h_gray) * highlight_weight,
        mid + (g - luma) * sat + (sg - s_gray) * shadow_weight + (hg - h_gray) * highlight_weight,
        mid + (b - luma) * sat + (sb - s_gray) * shadow_weight + (hb - h_gray) * highlight_weight,
    )
    return (clamp01(out[0]), clamp01(out[1]), clamp01(out[2]))


def lut_rgba(size: int, preset: dict[str, Any]) -> tuple[int, int, bytes]:
    """Return a horizontal-slice 2D atlas; R is fastest, then G, then B."""
    width = size * size
    height = size
    data = bytearray(width * height * 4)
    inv = 1.0 / (size - 1)
    for blue in range(size):
        for green in range(size):
            row = green * width
            for red in range(size):
                color = grade_pixel((red * inv, green * inv, blue * inv), preset)
                offset = (row + blue * size + red) * 4
                data[offset + 0] = int(math.floor(color[0] * 255.0 + 0.5))
                data[offset + 1] = int(math.floor(color[1] * 255.0 + 0.5))
                data[offset + 2] = int(math.floor(color[2] * 255.0 + 0.5))
                data[offset + 3] = 255
    return width, height, bytes(data)


def png_chunk(kind: bytes, payload: bytes) -> bytes:
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)


def write_png(path: Path, width: int, height: int, rgba: bytes) -> None:
    if len(rgba) != width * height * 4:
        raise ValueError(f"invalid RGBA size for {path}")
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # PNG filter: none, so bytes are deterministic.
        raw.extend(rgba[y * stride : (y + 1) * stride])
    png = bytearray(b"\x89PNG\r\n\x1a\n")
    png.extend(png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
    png.extend(png_chunk(b"IDAT", zlib.compress(bytes(raw), level=9)))
    png.extend(png_chunk(b"IEND", b""))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def fract(value: float) -> float:
    return value - math.floor(value)


def film_noise(x: float, y: float, phase: float) -> float:
    px = fract(x * 0.1031)
    py = fract(y * 0.1030)
    pz = fract(phase * 0.0973)
    dot_value = px * (py + 33.33) + py * (pz + 33.33) + pz * (px + 33.33)
    px = fract(px + dot_value)
    py = fract(py + dot_value)
    pz = fract(pz + dot_value)
    return fract((px + py) * pz) - 0.5


def grain_rgba(size: int) -> bytes:
    data = bytearray(size * size * 4)
    for y in range(size):
        for x in range(size):
            noise = film_noise(float(x), float(y), 37.0)
            value = int(math.floor((0.5 + noise) * 255.0 + 0.5))
            value = max(0, min(255, value))
            offset = (y * size + x) * 4
            data[offset + 0] = value
            data[offset + 1] = value
            data[offset + 2] = value
            data[offset + 3] = 255
    return bytes(data)


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse_preset_block(text: str, name: str) -> dict[str, Any]:
    match = re.search(rf"\b{name.lower()}:\s*\{{(.*?)\n\s*\}},", text, re.S)
    if not match:
        raise RuntimeError(f"could not find {name} preset in skyLightingRig.ts")
    block = match.group(1)

    def number(key: str) -> float:
        found = re.search(rf"\b{key}:\s*([-0-9.]+)", block)
        if not found:
            raise RuntimeError(f"could not find {name}.{key}")
        return float(found.group(1))

    def color(key: str) -> int:
        found = re.search(rf"\b{key}:\s*0x([0-9a-fA-F]+)", block)
        if not found:
            raise RuntimeError(f"could not find {name}.{key}")
        return int(found.group(1), 16)

    return {
        "bloom": number("bloom"),
        "vignette": number("vignette"),
        "grain": number("grain"),
        "sat": number("sat"),
        "contrast": number("contrast"),
        "tintS": color("tintS"),
        "tintH": color("tintH"),
    }


def verify_source(source_root: Path) -> dict[str, Any]:
    paths = {
        "grade": source_root / "src/render/post/grade.ts",
        "bloom": source_root / "src/render/post/bloom.ts",
        "wetReflections": source_root / "src/render/post/wetReflections.ts",
        "wetReflectionTrace": source_root / "src/render/post/wetReflectionTrace.ts",
        "shadowVolume": source_root / "src/render/post/shadowVolume.ts",
        "pipeline": source_root / "src/render/post/pipeline.ts",
        "skyLightingRig": source_root / "src/render/skyLightingRig.ts",
        "skyKey": source_root / "src/render/skyKey.ts",
        "view": source_root / "src/render/view.ts",
        "lowTierBudget": source_root / "src/render/lowTierBudget.ts",
    }
    missing = [str(path) for path in paths.values() if not path.exists()]
    if missing:
        raise RuntimeError("missing source files: " + ", ".join(missing))

    rig_text = paths["skyLightingRig"].read_text(encoding="utf-8")
    for phase in PHASES:
        parsed = parse_preset_block(rig_text, phase)
        expected = PRESETS[phase]
        for key, value in parsed.items():
            if abs(float(value) - float(expected[key])) > 1e-9:
                raise RuntimeError(f"{phase}.{key}: source={value} baked={expected[key]}")

    pipeline = paths["pipeline"].read_text(encoding="utf-8")
    wet = paths["wetReflectionTrace"].read_text(encoding="utf-8")
    checks = {
        "bloomThreshold": (str(BLOOM_THRESHOLD), re.search(r"FilmBloomPass\([^\n]*,\s*0\.23,\s*0\.3,\s*1\.10\)", pipeline) is not None),
        "bloomWarmMask": (f"{BLOOM_WARM_MASK_START:.2f}..{BLOOM_WARM_MASK_END:.2f}", "smoothstep(0.10, 0.43" in pipeline),
        "ssrMaxDistance": ("8", "ssr.maxDistance = 8;" in pipeline),
        "ssrThickness": ("0.08", "ssr.thickness = 0.08;" in pipeline),
        "ssrResolution": ("0.5", "pass.resolutionScale = 0.5;" in paths["wetReflections"].read_text(encoding="utf-8")),
        "glossySteps": ("44", re.search(r"glossySteps:\s*44", wet) is not None),
        "roughSteps": ("24", re.search(r"roughSteps:\s*24", wet) is not None),
        "maxStride": ("12", re.search(r"maxStride:\s*12", wet) is not None),
        "refineSteps": ("6", re.search(r"refineSteps:\s*6", wet) is not None),
    }
    failed = [name for name, (_, ok) in checks.items() if not ok]
    if failed:
        raise RuntimeError("source parameter drift: " + ", ".join(failed))

    return {
        "root": "../ashen-watch",
        "files": {
            key: {"path": str(path.relative_to(source_root)), "sha256": digest(path)}
            for key, path in paths.items()
        },
        "parsedPresets": {phase: parse_preset_block(rig_text, phase) for phase in PHASES},
        "checks": {key: value for key, (value, _) in checks.items()},
    }


def build_manifest(assets: dict[str, Any], source: dict[str, Any] | None) -> dict[str, Any]:
    presets = {}
    for phase in PHASES:
        preset = PRESETS[phase]
        nights = float(preset["stars"])
        presets[phase] = {
            "grade": {
                "saturation": preset["sat"],
                "contrast": preset["contrast"],
                "shadowTint": f"#{int(preset['tintS']):06X}",
                "highlightTint": f"#{int(preset['tintH']):06X}",
            },
            "bloom": {
                "intensity": preset["bloom"],
                "threshold": BLOOM_THRESHOLD,
                "radius": BLOOM_RADIUS,
                "warmMaskStart": BLOOM_WARM_MASK_START,
                "warmMaskEnd": BLOOM_WARM_MASK_END,
                "mipLevels": 5,
            },
            "vignette": preset["vignette"],
            "grain": preset["grain"],
            "highlight": {
                "threshold": round(3.0 + (0.92 - 3.0) * nights, 6),
                "kneeCool": round(0.82 + (3.7 - 0.82) * nights, 6),
                "kneeWarm": round(0.45 + (0.82 - 0.45) * nights, 6),
            },
        }
    return {
        "format": 1,
        "sourceOfTruth": {
            "gradeFormula": "src/render/post/grade.ts fillLUT()",
            "phaseRig": "src/render/skyLightingRig.ts RIGS",
            "filmOutput": "src/render/post/bloom.ts + pipeline.ts applyRig",
            "quality": "view.ts / pipeline.ts / wetReflectionTrace.ts / shadowVolume.ts / skyKey.ts / lowTierBudget.ts",
        },
        "ueLutSize": LUT16_SIZE,
        "sourceLutSize": LUT32_SIZE,
        "presets": presets,
        "quality": QUALITY,
        "assets": assets,
        "sourceCheck": source,
        "limitations": [
            "UE 5.8's built-in legacy LDR ColorGradingLUT samples a 16-slice atlas; the 32^3 source evaluation is retained only as an audit LUT.",
            "The Web bloom is a five-mip UnrealBloomPass with a warm-emitter mask and radius 0.30; UE stock bloom has no equivalent radius/mask controls.",
            "Film grain is driven by UE's FilmGrain shader and texture; phase intensities are source values but the temporal noise pattern is not bit-identical.",
            "Vignette, wet-mask SSR, and the custom ray-marched shadow-volume pass have no stock 1:1 UE post-process equivalent. Quality budgets are preserved for explicit/opt-in integration.",
        ],
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=GENERATED)
    parser.add_argument("--source-root", type=Path, default=DEFAULT_SOURCE_ROOT)
    parser.add_argument("--skip-source-check", action="store_true")
    args = parser.parse_args()

    out: Path = args.out
    source = None if args.skip_source_check else verify_source(args.source_root)
    assets: dict[str, Any] = {"lut16": {}, "lut32": {}, "grain": {}}

    for phase in PHASES:
        width32, height32, pixels32 = lut_rgba(LUT32_SIZE, PRESETS[phase])
        path32 = out / "LUT32" / f"T_AshFilmLUT32_{phase}.png"
        write_png(path32, width32, height32, pixels32)
        assets["lut32"][phase] = {
            "path": str(path32.relative_to(out)),
            "width": width32,
            "height": height32,
            "sha256": digest(path32),
        }

        width16, height16, pixels16 = lut_rgba(LUT16_SIZE, PRESETS[phase])
        path16 = out / "LUT16" / f"T_AshFilmLUT_{phase}.png"
        write_png(path16, width16, height16, pixels16)
        assets["lut16"][phase] = {
            "path": str(path16.relative_to(out)),
            "width": width16,
            "height": height16,
            "sha256": digest(path16),
        }

    grain_path = out / "Textures" / "T_AshFilmGrain.png"
    write_png(grain_path, GRAIN_SIZE, GRAIN_SIZE, grain_rgba(GRAIN_SIZE))
    assets["grain"] = {
        "path": str(grain_path.relative_to(out)),
        "width": GRAIN_SIZE,
        "height": GRAIN_SIZE,
        "sha256": digest(grain_path),
    }

    manifest = build_manifest(assets, source)
    manifest_path = out / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"ASH_FILM_GENERATE_OK {manifest_path}")
    for phase in PHASES:
        print(f"  LUT16 {phase}: {assets['lut16'][phase]['sha256']}")
        print(f"  LUT32 {phase}: {assets['lut32'][phase]['sha256']}")
    print(f"  Grain: {assets['grain']['sha256']}")


if __name__ == "__main__":
    main()
