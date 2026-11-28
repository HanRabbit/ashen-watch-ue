#!/usr/bin/env python3
"""Build the independent linear cames mask for the chapel leaded glazing.

This is intentionally an offline tool. The source Three material generates a
256x256 DataTexture mask in ``chapelWindows.ts``; glTF exports the same data
as image 6/5 atlases, but ``landmarks_1`` has no baseColorTexture and therefore
no alpha/opacity source. The result here is the missing green-channel mask.

The generated PNG is RGBA with:
  R = 0, G = exact source mask, B = 0, A = 255

Run:
  python3 Tools/cinematic_glass/build_cames.py
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GLB = ROOT / "SourceArt/three/landmarks.glb"
DEFAULT_TS = ROOT.parent / "ashen-watch/src/render/chapelWindows.ts"
DEFAULT_OUT = Path(__file__).resolve().parent / "generated"
SIZE = 256
COVERAGE_CLIP = 0.42
# The UE importer owns the actual mip chain. Keep its policy in the recipe so the
# generated mask cannot silently fall back to a no-mip or bilinear path.
MIP_POLICY = {
    "mode": "coverage_preserving_simple_average",
    "mip_gen_settings": "TMGS_SIMPLE_AVERAGE",
    "mip_gen_settings_cpp": "TMGS_SimpleAverage",
    "coverage_channel": "G",
    "coverage_threshold": COVERAGE_CLIP,
    "sampler_filter": "TF_TRILINEAR",
    "quality_goal": "preserve apparent cames coverage and avoid subpixel flicker",
}

CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    if magic != b"glTF" or version != 2 or total != len(raw):
        raise ValueError(f"not a complete glTF 2.0 GLB: {path}")
    offset, doc, binary = 12, None, b""
    while offset < total:
        length, chunk = struct.unpack_from("<II", raw, offset)
        payload = raw[offset + 8 : offset + 8 + length]
        if chunk == 0x4E4F534A:
            doc = json.loads(payload.decode().rstrip("\x00 "))
        elif chunk == 0x004E4942:
            binary = payload
        offset += 8 + length
    if doc is None or not binary:
        raise ValueError(f"GLB has no JSON/binary chunk: {path}")
    return doc, binary


def accessor(doc, binary, index):
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    dims = NC[a["type"]]
    dtype = np.dtype(CT[a["componentType"]])
    start = int(view.get("byteOffset", 0)) + int(a.get("byteOffset", 0))
    stride = int(view.get("byteStride", dtype.itemsize * dims))
    value = np.ndarray(
        (a["count"], dims),
        dtype=dtype,
        buffer=binary,
        offset=start,
        strides=(stride, dtype.itemsize),
    ).copy()
    return value.reshape(-1) if dims == 1 else value


def primitive_for_material(doc, name):
    for primitive in doc["meshes"][0]["primitives"]:
        material = doc["materials"][primitive["material"]]
        if material.get("name") == name:
            return primitive, material
    raise ValueError(f"missing glTF material/primitive: {name}")


def image_for_texture(doc, binary, texture_ref):
    texture = doc["textures"][int(texture_ref["index"])]
    image_index = int(texture["source"])
    image = doc["images"][image_index]
    if "bufferView" not in image:
        raise ValueError(f"texture image {image_index} is not embedded")
    view = doc["bufferViews"][image["bufferView"]]
    start = int(view.get("byteOffset", 0))
    payload = binary[start : start + int(view["byteLength"])]
    rgba = np.asarray(Image.open(io.BytesIO(payload)).convert("RGBA"))
    return rgba, image_index, image.get("mimeType", "")


def smoothstep(a, b, value):
    # THREE.MathUtils.smoothstep(value, a, b)
    if value <= a:
        return 0.0
    if value >= b:
        return 1.0
    t = (value - a) / (b - a)
    return t * t * (3.0 - 2.0 * t)


def js_round(value):
    # Math.round: half values go toward +infinity, including negative half
    # values that are relevant around the cell boundaries.
    return math.floor(value + 0.5)


def source_mask():
    """Line-for-line reproduction of chapelWindows.ts lines 175-202."""
    tau = math.pi * 2.0
    mask = np.empty((SIZE, SIZE), dtype=np.uint8)
    for j in range(SIZE):
        for i in range(SIZE):
            u = (i + 0.5) / SIZE
            v = (j + 0.5) / SIZE
            x = (u + 0.0031 * math.sin(tau * (2 * v + u))) * 6
            y = (v + 0.0028 * math.sin(tau * (u + 2 * v))) * 5
            row = math.floor(y)
            bond = (row % 5 + 5) % 5
            xx = x + [0, 0.04, 0.02, 0.53, 0.52][bond]
            dx = xx - js_round(xx)
            dy = y - js_round(y)
            along_x = abs(dx) * 0.253 < abs(dy) * 0.352
            mm = (abs(dx) * 0.253 if along_x else abs(dy) * 0.352) * 1000.0
            pane = smoothstep(2.8, 7.2, mm)
            came = 1.0 - pane
            # Uint8Array assignment truncates the positive float toward zero.
            mask[j, i] = int(255.0 * came)
    return mask


def rgba_mask(mask):
    rgba = np.zeros((SIZE, SIZE, 4), dtype=np.uint8)
    rgba[:, :, 1] = mask
    rgba[:, :, 3] = 255
    return rgba


def signal_metrics(mask, signal):
    values = mask.astype(np.float64) / 255.0
    flat_signal = signal.astype(np.float64).reshape(-1)
    flat_mask = values.reshape(-1)
    if flat_signal.std() < 1e-12:
        correlation = 0.0
    else:
        correlation = float(np.corrcoef(flat_mask, flat_signal)[0, 1])
    target_threshold = float(np.quantile(flat_signal, 0.95))
    target = flat_signal >= target_threshold
    selected = flat_mask >= COVERAGE_CLIP
    intersection = int(np.logical_and(target, selected).sum())
    union = int(np.logical_or(target, selected).sum())
    return {
        "correlation": correlation,
        "target_threshold": target_threshold,
        "mask_pixels": int(selected.sum()),
        "target_pixels": int(target.sum()),
        "precision": float(intersection / max(int(selected.sum()), 1)),
        "recall": float(intersection / max(int(target.sum()), 1)),
        "iou": float(intersection / max(union, 1)),
    }


def orientation_validation(mask, base_rgba, rough_rgba):
    base_signal = 255.0 - base_rgba[:, :, :3].mean(axis=2)
    rough_signal = rough_rgba[:, :, 1].astype(np.float64)
    candidates = {
        "as_authored": mask,
        "flip_y": mask[::-1].copy(),
    }
    rows = {}
    for name, candidate in candidates.items():
        rows[name] = {
            "base_color": signal_metrics(candidate, base_signal),
            "packed_roughness_G": signal_metrics(candidate, rough_signal),
        }
        rows[name]["combined_correlation"] = float(
            0.5
            * (
                rows[name]["base_color"]["correlation"]
                + rows[name]["packed_roughness_G"]["correlation"]
            )
        )
    selected = max(rows, key=lambda name: rows[name]["combined_correlation"])
    return selected, rows


def triangle_centroids(doc, binary, primitive):
    positions = accessor(doc, binary, primitive["attributes"]["POSITION"]).astype(np.float64)
    uvs = accessor(doc, binary, primitive["attributes"]["TEXCOORD_0"]).astype(np.float64)
    indices = accessor(doc, binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
    return positions[indices].mean(axis=1), uvs[indices].mean(axis=1)


def uv_layout_validation(doc, binary, cames_primitive, glass_primitive):
    cames_pos, cames_uv = triangle_centroids(doc, binary, cames_primitive)
    glass_pos, glass_uv = triangle_centroids(doc, binary, glass_primitive)
    # The source clones the glass geometry for the cames and offsets it by 3 mm
    # along the wall normal. There are a few extra glass triangles, so match by
    # position rather than by vertex count.
    d2 = ((cames_pos[:, None, :] - glass_pos[None, :, :]) ** 2).sum(axis=2)
    nearest = d2.argmin(axis=1)
    distances = np.sqrt(d2[np.arange(len(cames_pos)), nearest])
    uv_errors = np.linalg.norm(cames_uv - glass_uv[nearest], axis=1)
    matched = distances <= 0.005
    return {
        "cames_triangles": int(len(cames_pos)),
        "glass_triangles": int(len(glass_pos)),
        "matched_triangles": int(matched.sum()),
        "matched_ratio": float(matched.mean()),
        "max_position_delta_m": float(distances[matched].max()) if matched.any() else None,
        "max_uv_delta": float(uv_errors[matched].max()) if matched.any() else None,
        "uv_match": bool(matched.all() and uv_errors[matched].max() <= 1e-5),
        "source_note": "cames and glass are the same 0.003 m-offset panel; UV0 is shared",
    }


def source_contract(ts_path):
    text = ts_path.read_text()
    required = [
        "const size = 256",
        "const x = (u + 0.0031 * Math.sin(tau * (2 * v + u))) * 6;",
        "const y = (v + 0.0028 * Math.sin(tau * (u + 2 * v))) * 5;",
        "const pane = smooth(2.8, 7.2, mm), came = 1 - pane;",
        "mask.set([0, 255 * came, 0, 255], k);",
        "alphaMap: texture(mask)",
        "alphaTest: 0.42",
        "metalness: 0.44",
        "roughness: 0.69",
        "normalMap",
    ]
    missing = [snippet for snippet in required if snippet not in text]
    if missing:
        raise RuntimeError(f"source formula contract changed; missing: {missing}")
    line = text[: text.index(required[0])].count("\n") + 1
    return {
        "path": str(ts_path),
        "sha256": hashlib.sha256(text.encode()).hexdigest(),
        "line_start": line,
        "required_snippets": required,
    }


def coverage_report(mask):
    values = mask.astype(np.float64) / 255.0
    return {
        "size": [SIZE, SIZE],
        "green_min": int(mask.min()),
        "green_max": int(mask.max()),
        "green_mean": float(values.mean()),
        "nonzero_fraction": float((values > 0.0).mean()),
        "coverage_at_clip_0_42": float((values >= COVERAGE_CLIP).mean()),
        "coverage_at_clip_0_42_percent": float((values >= COVERAGE_CLIP).mean() * 100.0),
        "clip_required_green_byte": int(math.ceil(COVERAGE_CLIP * 255.0)),
    }


def material_recipe(doc, mask_path, normal_index):
    cames_primitive, cames_material = primitive_for_material(doc, "landmarks_1")
    del cames_primitive
    pbr = cames_material.get("pbrMetallicRoughness", {})
    normal_texture = cames_material.get("normalTexture", {})
    return {
        "asset": "/Game/ThreePlayable/CinematicChapel/M_AW_QuarryCames",
        "mask_texture": "/Game/ThreePlayable/CinematicChapel/Textures/T_AW_QuarryCames_Mask",
        "mask_png": str(mask_path),
        "mask_channel": "G",
        "blend_mode": "BLEND_MASKED",
        "two_sided": True,
        "opacity_mask_clip": COVERAGE_CLIP,
        "base_color_factor": pbr.get("baseColorFactor", [0.0356013, 0.0382044, 0.0382044, 1.0]),
        "metallic": float(pbr.get("metallicFactor", 0.44)),
        "roughness": float(pbr.get("roughnessFactor", 0.69)),
        "normal_texture": f"/Game/ThreeOriginal/landmarks/landmarks/Textures/landmarks_texture_{normal_index}",
        "normal_scale": float(normal_texture.get("scale", 1.0)),
        "mip_policy": MIP_POLICY,
        "texture_import": {
            "srgb": False,
            "compression": "TC_MASKS",
            "mip_gen_settings": MIP_POLICY["mip_gen_settings"],
            "filter": MIP_POLICY["sampler_filter"],
            "address_x": "TA_WRAP",
            "address_y": "TA_WRAP",
            "reason": "simple-average mips with green >= 0.42 coverage preservation; trilinear sampling for quality-first minification",
            "mip_policy": MIP_POLICY,
        },
        "source_material": "landmarks_1",
        "source_alpha_mode": cames_material.get("alphaMode"),
        "source_alpha_cutoff": cames_material.get("alphaCutoff"),
        "source_has_base_color_texture": "baseColorTexture" in pbr,
        "source_has_metallic_roughness_texture": "metallicRoughnessTexture" in pbr,
        "source_normal_texture_index": int(normal_texture.get("index", normal_index)),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--glb", type=Path, default=DEFAULT_GLB)
    parser.add_argument("--ts-source", type=Path, default=DEFAULT_TS)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument(
        "--allow-orientation-failure",
        action="store_true",
        help="write the selected candidate even if source/atlas orientation validation says flip_y",
    )
    parser.add_argument(
        "--flip-y",
        action="store_true",
        help="diagnostic only: write the vertical-flipped candidate for an importer mismatch",
    )
    args = parser.parse_args()

    doc, binary = read_glb(args.glb)
    contract = source_contract(args.ts_source)
    cames_primitive, cames_material = primitive_for_material(doc, "landmarks_1")
    glass_primitive, glass_material = primitive_for_material(doc, "landmarks_2")
    pbr = glass_material["pbrMetallicRoughness"]
    base_rgba, base_image_index, _ = image_for_texture(doc, binary, pbr["baseColorTexture"])
    rough_rgba, rough_image_index, _ = image_for_texture(doc, binary, pbr["metallicRoughnessTexture"])
    normal_rgba, normal_image_index, _ = image_for_texture(doc, binary, glass_material["normalTexture"])
    del normal_rgba
    for label, image in (("base", base_rgba), ("roughness", rough_rgba)):
        if image.shape != (SIZE, SIZE, 4):
            raise RuntimeError(f"{label} atlas is not {SIZE}x{SIZE} RGBA: {image.shape}")

    mask = source_mask()
    selected, orientations = orientation_validation(mask, base_rgba, rough_rgba)
    if selected != "as_authored" and not args.allow_orientation_failure:
        raise RuntimeError(
            "mask/atlas orientation validation selected flip_y; inspect source atlas before overriding"
        )
    output_mask = mask if selected == "as_authored" else mask[::-1].copy()
    if args.flip_y:
        output_mask = mask[::-1].copy()
        selected = "flip_y_override"
    coverage = coverage_report(output_mask)
    uv_layout = uv_layout_validation(doc, binary, cames_primitive, glass_primitive)
    if not uv_layout["uv_match"]:
        raise RuntimeError(f"cames/glass UV layout mismatch: {uv_layout}")

    args.out_dir.mkdir(parents=True, exist_ok=True)
    mask_path = args.out_dir / "T_AW_QuarryCames_Mask.png"
    report_path = args.out_dir / "cames_report.json"
    material_path = args.out_dir / "M_AW_QuarryCames.material.json"
    mask_rgba = rgba_mask(output_mask)
    Image.fromarray(mask_rgba).save(mask_path)
    report = {
        "source": str(args.glb),
        "source_formula": contract,
        "mask": {
            "path": str(mask_path),
            "channels": {"r": 0, "g": "source mask", "b": 0, "a": 255},
            "linear": True,
            "orientation": selected,
            "rgba_sha256": hashlib.sha256(mask_rgba.tobytes()).hexdigest(),
            "mip_policy": MIP_POLICY,
            "orientation_validation": orientations,
            "coverage": coverage,
        },
        "uv_layout": uv_layout,
        "source_atlas_images": {
            "base_color_image": base_image_index,
            "packed_roughness_image": rough_image_index,
            "normal_image": normal_image_index,
        },
        "source_materials": {
            "cames": {
                "name": cames_material.get("name"),
                "alpha_mode": cames_material.get("alphaMode"),
                "alpha_cutoff": cames_material.get("alphaCutoff"),
                "has_base_color_texture": "baseColorTexture" in cames_material.get("pbrMetallicRoughness", {}),
                "metallic": cames_material.get("pbrMetallicRoughness", {}).get("metallicFactor"),
                "roughness": cames_material.get("pbrMetallicRoughness", {}).get("roughnessFactor"),
                "normal_texture_index": cames_material.get("normalTexture", {}).get("index"),
            },
            "glass": {
                "name": glass_material.get("name"),
                "alpha_mode": glass_material.get("alphaMode"),
                "base_color_texture": pbr.get("baseColorTexture", {}).get("index"),
                "metallic_roughness_texture": pbr.get("metallicRoughnessTexture", {}).get("index"),
            },
        },
    }
    report_path.write_text(json.dumps(report, indent=2) + "\n")
    recipe = material_recipe(doc, mask_path, normal_image_index)
    material_path.write_text(json.dumps(recipe, indent=2) + "\n")
    print("CAMES_MASK_READY", mask_path)
    print("CAMES_REPORT_READY", report_path)
    print("CAMES_MATERIAL_READY", material_path)
    print("CAMES_ORIENTATION", selected)
    print("CAMES_COVERAGE_0_42", f"{coverage['coverage_at_clip_0_42_percent']:.3f}%")
    print("CAMES_UV_MATCH", uv_layout["uv_match"], "triangles", uv_layout["matched_triangles"])


if __name__ == "__main__":
    main()
