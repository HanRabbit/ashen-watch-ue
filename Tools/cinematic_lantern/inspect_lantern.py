#!/usr/bin/env python3
"""Read-only GLB inspection for the incoming Hyper3D WatchLantern.

This tool never opens Unreal. It decodes the GLB itself, reports PBR/alpha/
transmission materials, world-space bounds, UV and topology components, and
provides conservative handle/light-source/shell candidates for manual review.
It also emits orthographic point/wire evidence and a section when requested.

The target GLB is optional: if it has not been downloaded yet, the tool exits
cleanly and writes a ``target_missing`` report. It never generates a new model.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import json
import math
import re
import struct
from pathlib import Path
from typing import Any

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_GLB = ROOT / "SourceArt/cinematic_dressing/WatchLantern.glb"
DEFAULT_OUT = Path(__file__).resolve().parent / "generated"

COMPONENT_DTYPES = {
    5120: np.int8,
    5121: np.uint8,
    5122: np.int16,
    5123: np.uint16,
    5125: np.uint32,
    5126: np.float32,
}
TYPE_COMPONENTS = {
    "SCALAR": 1,
    "VEC2": 2,
    "VEC3": 3,
    "VEC4": 4,
    "MAT2": 4,
    "MAT3": 9,
    "MAT4": 16,
}
GLASS_WORDS = re.compile(r"glass|glaze|lens|window|pane|crystal|transparent", re.I)
EMISSIVE_WORDS = re.compile(r"wick|flame|glow|light|bulb|candle|ember|emissive|core|fire", re.I)
METAL_WORDS = re.compile(r"metal|iron|steel|brass|bronze|handle|bail|wire|frame", re.I)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def read_glb(path: Path) -> tuple[dict[str, Any], bytes, dict[str, Any]]:
    require(path.is_file(), f"missing GLB: {path}")
    raw = path.read_bytes()
    require(len(raw) >= 20, f"GLB too short: {path}")
    magic, version, declared = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF", f"not a GLB: {path}")
    require(version == 2, f"unsupported GLB version: {version}")
    require(declared == len(raw), f"GLB size mismatch: header={declared}, disk={len(raw)}")
    offset = 12
    json_chunk = None
    binary = b""
    chunks: list[dict[str, Any]] = []
    while offset < len(raw):
        require(offset + 8 <= len(raw), "truncated GLB chunk header")
        length, kind = struct.unpack_from("<II", raw, offset)
        offset += 8
        require(offset + length <= len(raw), "truncated GLB chunk")
        payload = raw[offset : offset + length]
        offset += length
        chunks.append({"kind": "JSON" if kind == 0x4E4F534A else "BIN" if kind == 0x004E4942 else hex(kind), "bytes": length})
        if kind == 0x4E4F534A:
            json_chunk = payload
        elif kind == 0x004E4942 and not binary:
            binary = payload
    require(json_chunk is not None, "GLB has no JSON chunk")
    doc = json.loads(json_chunk.decode("utf-8").rstrip("\x00 "))
    summary = {
        "path": str(path.resolve()),
        "bytes": len(raw),
        "sha256": sha256(path),
        "glb_version": version,
        "json_bytes": len(json_chunk),
        "bin_bytes": len(binary),
        "chunks": chunks,
    }
    return doc, binary, summary


def accessor_array(doc: dict[str, Any], binary: bytes, index: int) -> np.ndarray:
    accessor = (doc.get("accessors") or [])[index]
    require("bufferView" in accessor, f"accessor {index} has no bufferView")
    view = (doc.get("bufferViews") or [])[int(accessor["bufferView"])]
    dtype = np.dtype(COMPONENT_DTYPES[int(accessor["componentType"])])
    comps = TYPE_COMPONENTS[str(accessor["type"])]
    start = int(view.get("byteOffset", 0)) + int(accessor.get("byteOffset", 0))
    stride = int(view.get("byteStride", dtype.itemsize * comps))
    values = np.ndarray(
        (int(accessor["count"]), comps),
        dtype=dtype,
        buffer=binary,
        offset=start,
        strides=(stride, dtype.itemsize),
    ).copy()
    result = values.reshape(-1) if comps == 1 else values
    if accessor.get("normalized") and dtype.kind in "ui":
        result = result.astype(np.float64) / float(np.iinfo(dtype).max)
    return result


def identity() -> np.ndarray:
    return np.eye(4, dtype=np.float64)


def node_matrix(node: dict[str, Any]) -> np.ndarray:
    if "matrix" in node:
        # glTF matrix is column-major.
        return np.asarray(node["matrix"], dtype=np.float64).reshape(4, 4).T
    translation = np.asarray(node.get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
    scale = np.asarray(node.get("scale", [1.0, 1.0, 1.0]), dtype=np.float64)
    x, y, z, w = [float(v) for v in node.get("rotation", [0.0, 0.0, 0.0, 1.0])]
    norm = math.sqrt(x * x + y * y + z * z + w * w)
    require(norm > 1e-12, "zero quaternion in node")
    x, y, z, w = x / norm, y / norm, z / norm, w / norm
    rotation = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0.0],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0.0],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ], dtype=np.float64)
    result = np.eye(4, dtype=np.float64)
    result[:3, :3] = rotation[:3, :3] @ np.diag(scale)
    result[:3, 3] = translation
    return result


def world_nodes(doc: dict[str, Any]) -> list[tuple[int, np.ndarray]]:
    nodes = doc.get("nodes") or []
    scenes = doc.get("scenes") or []
    result: list[tuple[int, np.ndarray]] = []
    seen: set[int] = set()

    def visit(index: int, parent: np.ndarray) -> None:
        require(0 <= index < len(nodes), f"invalid node {index}")
        require(index not in seen, f"node cycle at {index}")
        seen.add(index)
        world = parent @ node_matrix(nodes[index])
        result.append((index, world))
        for child in nodes[index].get("children", []):
            visit(int(child), world)

    roots = scenes[int(doc.get("scene", 0))].get("nodes", []) if scenes else range(len(nodes))
    for root in roots:
        visit(int(root), identity())
    return result


def transform_points(points: np.ndarray, matrix: np.ndarray) -> np.ndarray:
    homogeneous = np.concatenate([points, np.ones((len(points), 1), dtype=np.float64)], axis=1)
    transformed = homogeneous @ matrix.T
    return transformed[:, :3] / transformed[:, 3:4]


def bounds_from_points(points: np.ndarray) -> np.ndarray:
    return np.stack([points.min(axis=0), points.max(axis=0)])


def bounds_to_ue(bounds: np.ndarray) -> dict[str, Any]:
    minimum = np.asarray(bounds[0], dtype=np.float64)
    maximum = np.asarray(bounds[1], dtype=np.float64)
    min_ue = np.array([100 * minimum[0], 100 * minimum[2], 100 * minimum[1]])
    max_ue = np.array([100 * maximum[0], 100 * maximum[2], 100 * maximum[1]])
    return {
        "gltf_m": {"min": minimum.tolist(), "max": maximum.tolist()},
        "ue_cm": {
            "min": min_ue.tolist(),
            "max": max_ue.tolist(),
            "size": (max_ue - min_ue).tolist(),
            "center": ((max_ue + min_ue) * 0.5).tolist(),
        },
    }


def image_bytes(doc: dict[str, Any], binary: bytes, index: int, source_path: Path) -> bytes:
    image = (doc.get("images") or [])[index]
    if "bufferView" in image:
        view = (doc.get("bufferViews") or [])[int(image["bufferView"])]
        start = int(view.get("byteOffset", 0))
        return binary[start : start + int(view["byteLength"])]
    uri = str(image.get("uri", ""))
    if uri.startswith("data:"):
        import base64
        return base64.b64decode(uri.split(",", 1)[1])
    require(uri, f"image {index} has no payload")
    return (source_path.parent / uri).read_bytes()


def image_summary(doc: dict[str, Any], binary: bytes, index: int, source_path: Path) -> dict[str, Any]:
    payload = image_bytes(doc, binary, index, source_path)
    result: dict[str, Any] = {
        "index": index,
        "bytes": len(payload),
        "sha256": hashlib.sha256(payload).hexdigest(),
        "mime": (doc.get("images") or [])[index].get("mimeType", ""),
    }
    try:
        image = Image.open(io.BytesIO(payload)).convert("RGBA")
        pixels = np.asarray(image)
        alpha = pixels[:, :, 3]
        result.update({
            "width": image.width,
            "height": image.height,
            "mode": image.mode,
            "alpha_min": int(alpha.min()),
            "alpha_max": int(alpha.max()),
            "alpha_unique_count": int(len(np.unique(alpha))),
        })
    except Exception as error:
        result["decode_error"] = str(error)
    return result


def material_report(doc: dict[str, Any], binary: bytes, source_path: Path) -> tuple[list[dict[str, Any]], dict[int, dict[str, Any]]]:
    textures = doc.get("textures") or []
    images = {i: image_summary(doc, binary, i, source_path) for i in range(len(doc.get("images") or []))}
    materials: list[dict[str, Any]] = []
    by_index: dict[int, dict[str, Any]] = {}
    for index, material in enumerate(doc.get("materials") or []):
        pbr = material.get("pbrMetallicRoughness") or {}
        extensions = material.get("extensions") or {}
        name = str(material.get("name", ""))
        role_info: dict[str, Any] = {}
        for role, parent, key in (
            ("base_color", pbr, "baseColorTexture"),
            ("metallic_roughness", pbr, "metallicRoughnessTexture"),
            ("normal", material, "normalTexture"),
            ("occlusion", material, "occlusionTexture"),
            ("emissive", material, "emissiveTexture"),
        ):
            ref = parent.get(key)
            if not ref:
                role_info[role] = None
                continue
            texture_index = int(ref["index"])
            texture = textures[texture_index]
            image_index = int(texture["source"])
            item = dict(images[image_index])
            item.update({"texture_index": texture_index, "tex_coord": int(ref.get("texCoord", 0))})
            role_info[role] = item
        emissive = [float(v) for v in material.get("emissiveFactor", [0.0, 0.0, 0.0])]
        strength = float((extensions.get("KHR_materials_emissive_strength") or {}).get("emissiveStrength", 1.0))
        item = {
            "index": index,
            "name": name,
            "alpha_mode": material.get("alphaMode", "OPAQUE"),
            "alpha_cutoff": float(material.get("alphaCutoff", 0.5)),
            "double_sided": bool(material.get("doubleSided", False)),
            "base_color_factor": [float(v) for v in pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])],
            "metallic_factor": float(pbr.get("metallicFactor", 1.0)),
            "roughness_factor": float(pbr.get("roughnessFactor", 1.0)),
            "emissive_factor": emissive,
            "emissive_strength": strength,
            "extensions": {key: extensions[key] for key in sorted(extensions)},
            "roles": role_info,
            "glass_name": bool(GLASS_WORDS.search(name)),
            "emissive_name": bool(EMISSIVE_WORDS.search(name)),
            "metal_name": bool(METAL_WORDS.search(name)),
            "transmission": float((extensions.get("KHR_materials_transmission") or {}).get("transmissionFactor", 0.0)),
            "ior": float((extensions.get("KHR_materials_ior") or {}).get("ior", 1.5)),
            "volume": bool(extensions.get("KHR_materials_volume")),
            "emissive": bool(max(emissive, default=0.0) * strength > 1e-4),
        }
        materials.append(item)
        by_index[index] = item
    return materials, by_index


def triangles_for_primitive(doc: dict[str, Any], binary: bytes, primitive: dict[str, Any], world: np.ndarray) -> np.ndarray | None:
    mode = int(primitive.get("mode", 4))
    if mode != 4:
        return None
    positions = accessor_array(doc, binary, int(primitive["attributes"]["POSITION"])).astype(np.float64)
    if "indices" in primitive:
        indices = accessor_array(doc, binary, int(primitive["indices"])).astype(np.int64).reshape(-1, 3)
    else:
        indices = np.arange(len(positions), dtype=np.int64).reshape(-1, 3)
    transformed = transform_points(positions, world)
    return transformed[indices]


def component_report(triangles: np.ndarray, material: dict[str, Any], primitive_key: str) -> dict[str, Any]:
    """Split a triangle soup by welded-position connectivity; report top parts."""
    if len(triangles) == 0:
        return {"count": 0, "parts": []}
    positions = triangles.reshape(-1, 3)
    keys = np.round(positions / 1e-5).astype(np.int64)
    unique, welded = np.unique(keys, axis=0, return_inverse=True)
    parent = np.arange(len(unique), dtype=np.int64)

    def find(value: int) -> int:
        while parent[value] != value:
            parent[value] = parent[parent[value]]
            value = int(parent[value])
        return value

    def union(a: int, b: int) -> None:
        a, b = find(a), find(b)
        if a != b:
            parent[b] = a

    welded_triangles = welded.reshape(-1, 3)
    for a, b, c in welded_triangles:
        union(int(a), int(b))
        union(int(a), int(c))
    roots = np.array([find(int(v)) for v in welded_triangles[:, 0]], dtype=np.int64)
    groups: dict[int, list[int]] = {}
    for triangle_index, root in enumerate(roots):
        groups.setdefault(int(root), []).append(triangle_index)
    parts = []
    for group in groups.values():
        tri = triangles[np.asarray(group, dtype=np.int64)]
        points = tri.reshape(-1, 3)
        lo, hi = points.min(axis=0), points.max(axis=0)
        extent = hi - lo
        area = float(np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1).sum() * 0.5)
        largest = float(max(extent.max(), 1e-9))
        top_band = points[points[:, 1] >= hi[1] - max(0.005, extent[1] * 0.05)]
        top_band_1cm = points[points[:, 1] >= hi[1] - 0.01]
        top_band_2cm = points[points[:, 1] >= hi[1] - 0.02]
        top_tip = points[points[:, 1] >= hi[1] - 1e-6]
        bottom_band = points[points[:, 1] <= lo[1] + max(0.005, extent[1] * 0.05)]
        parts.append({
            "triangles": int(len(tri)),
            "bounds_gltf_m": {"min": lo.tolist(), "max": hi.tolist()},
            "center_gltf_m": ((lo + hi) * 0.5).tolist(),
            "top_center_gltf_m": top_band.mean(axis=0).tolist(),
            "top_center_1cm_gltf_m": top_band_1cm.mean(axis=0).tolist(),
            "top_center_2cm_gltf_m": top_band_2cm.mean(axis=0).tolist(),
            "top_tip_gltf_m": top_tip.mean(axis=0).tolist(),
            "bottom_center_gltf_m": bottom_band.mean(axis=0).tolist(),
            "extent_m": extent.tolist(),
            "thinness": float(extent.min() / largest),
            "area_m2": area,
            "material": material["name"],
        })
    parts.sort(key=lambda item: (item["area_m2"], item["triangles"]), reverse=True)
    for index, part in enumerate(parts):
        part["part_index"] = index
    return {"count": len(parts), "parts": parts[:80]}


def ray_blocking(triangles: np.ndarray, materials: list[dict[str, Any]], source: np.ndarray, directions: np.ndarray) -> dict[str, Any]:
    """Conservative nearest-hit shell probe; transparent/transmission surfaces are pass-through."""
    if len(triangles) == 0:
        return {"rays": 0, "blocked": 0, "open": 0, "blocked_fraction": 0.0, "hits": []}
    blocking = np.array([
        not (mat["alpha_mode"] != "OPAQUE" or mat["transmission"] > 0.0)
        for mat in materials
    ], dtype=bool)
    glass_blocking = np.array([
        bool(mat["glass_name"] and mat["alpha_mode"] == "OPAQUE" and mat["transmission"] <= 0.0)
        for mat in materials
    ], dtype=bool)
    hits = []
    blocked = 0
    glass_blocked = 0
    for direction in directions:
        edge1 = triangles[:, 1] - triangles[:, 0]
        edge2 = triangles[:, 2] - triangles[:, 0]
        pvec = np.cross(direction, edge2)
        det = np.einsum("ij,ij->i", edge1, pvec)
        valid = np.abs(det) > 1e-9
        inv = np.divide(1.0, det, out=np.zeros_like(det), where=valid)
        tvec = source - triangles[:, 0]
        u = np.einsum("ij,ij->i", tvec, pvec) * inv
        qvec = np.cross(tvec, edge1)
        v = np.einsum("j,ij->i", direction, qvec) * inv
        t = np.einsum("ij,ij->i", edge2, qvec) * inv
        hit = valid & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-4)
        if not hit.any():
            continue
        hit_indices = np.flatnonzero(hit)
        nearest = int(hit_indices[np.argmin(t[hit_indices])])
        material_index = int(triangles_meta_material.get(nearest, 0))
        is_blocking = bool(blocking[material_index]) if material_index < len(blocking) else True
        is_glass_blocking = bool(glass_blocking[material_index]) if material_index < len(glass_blocking) else False
        hits.append({
            "direction_gltf": direction.tolist(),
            "distance_m": float(t[nearest]),
            "material": materials[material_index]["name"] if material_index < len(materials) else "",
            "blocking": is_blocking,
            "glass_blocking": is_glass_blocking,
        })
        blocked += int(is_blocking)
        glass_blocked += int(is_glass_blocking)
    return {
        "rays": int(len(directions)),
        "blocked": blocked,
        "glass_blocked": glass_blocked,
        "open": int(len(directions) - blocked),
        "blocked_fraction": float(blocked / max(len(directions), 1)),
        "hits": hits[:16],
    }


# This array is filled by inspect_glb before ray_blocking; keeping it module-level
# makes the vectorized triangle probe compact without copying 8 million floats.
triangles_meta_material: dict[int, int] = {}


def fibonacci_directions(count: int) -> np.ndarray:
    indices = np.arange(count, dtype=np.float64) + 0.5
    z = 1.0 - 2.0 * indices / count
    radius = np.sqrt(np.maximum(0.0, 1.0 - z * z))
    angle = math.pi * (3.0 - math.sqrt(5.0)) * indices
    return np.stack([radius * np.cos(angle), z, radius * np.sin(angle)], axis=1)


def inspect_glb(path: Path, render_dir: Path | None = None, render_size: int = 768) -> dict[str, Any]:
    doc, binary, summary = read_glb(path)
    materials, material_by_index = material_report(doc, binary, path)
    nodes = world_nodes(doc)
    primitive_rows = []
    all_triangles = []
    all_material_indices = []
    overall_lo = None
    overall_hi = None
    for node_index, world in nodes:
        node = (doc.get("nodes") or [])[node_index]
        if "mesh" not in node:
            continue
        mesh = (doc.get("meshes") or [])[int(node["mesh"])]
        for primitive_index, primitive in enumerate(mesh.get("primitives") or []):
            triangles = triangles_for_primitive(doc, binary, primitive, world)
            if triangles is None:
                continue
            material_index = int(primitive.get("material", 0))
            material = material_by_index.get(material_index, {"name": "", "alpha_mode": "OPAQUE", "transmission": 0.0, "glass_name": False})
            points = triangles.reshape(-1, 3)
            lo, hi = points.min(axis=0), points.max(axis=0)
            overall_lo = lo if overall_lo is None else np.minimum(overall_lo, lo)
            overall_hi = hi if overall_hi is None else np.maximum(overall_hi, hi)
            uv_bounds = None
            if "TEXCOORD_0" in primitive.get("attributes", {}):
                uv = accessor_array(doc, binary, int(primitive["attributes"]["TEXCOORD_0"])).astype(np.float64)
                uv_bounds = {"min": uv.min(axis=0).tolist(), "max": uv.max(axis=0).tolist()}
            components = component_report(triangles, material, f"{node_index}:{primitive_index}")
            key = f"{node.get('name', 'node')}:{mesh.get('name', 'mesh')}:{primitive_index}"
            primitive_rows.append({
                "key": key,
                "node_index": node_index,
                "node_name": node.get("name", ""),
                "mesh_name": mesh.get("name", ""),
                "primitive_index": primitive_index,
                "material_index": material_index,
                "material": material["name"],
                "triangles": int(len(triangles)),
                "uv0_bounds": uv_bounds,
                "has_normals": "NORMAL" in primitive.get("attributes", {}),
                "has_tangents": "TANGENT" in primitive.get("attributes", {}),
                "bounds_gltf_m": {"min": lo.tolist(), "max": hi.tolist()},
                "components": components,
            })
            all_triangles.append(triangles)
            all_material_indices.append(np.full(len(triangles), material_index, dtype=np.int64))
    if all_triangles:
        triangles_all = np.concatenate(all_triangles, axis=0)
        triangle_material = np.concatenate(all_material_indices, axis=0)
        overall_bounds = np.stack([overall_lo, overall_hi])
        # The nearest-hit routine needs a flat triangle-to-material lookup.
        triangles_meta_material.clear()
        for index, material_index in enumerate(triangle_material.tolist()):
            triangles_meta_material[index] = int(material_index)
    else:
        triangles_all = np.empty((0, 3, 3), dtype=np.float64)
        triangle_material = np.empty(0, dtype=np.int64)
        overall_bounds = None
    ue = bounds_to_ue(overall_bounds) if overall_bounds is not None else None
    light_parts = []
    wick_parts = []
    handle_parts = []
    glass_parts = []
    for row in primitive_rows:
        material = material_by_index.get(row["material_index"], {})
        for part in row["components"]["parts"]:
            part = dict(part)
            part["primitive"] = row["key"]
            part["uv0_bounds"] = row["uv0_bounds"]
            if material.get("emissive") or material.get("emissive_name"):
                light_parts.append(part)
            if material.get("glass_name") or material.get("transmission", 0) > 0:
                glass_parts.append(part)
            if material.get("metal_name") or material.get("metallic_factor", 0) > 0.5:
                # A handle candidate is a top, relatively narrow metal part.
                if overall_bounds is not None:
                    height = overall_bounds[1, 1] - overall_bounds[0, 1]
                    top = float(part["center_gltf_m"][1])
                    if height > 0 and top > overall_bounds[0, 1] + 0.55 * height and part["thinness"] < 0.65:
                        handle_parts.append(part)
    light_parts.sort(key=lambda p: (p["area_m2"], p["triangles"]))
    handle_parts.sort(key=lambda p: (p["thinness"], -p["area_m2"]))
    all_parts = [
        dict(part, primitive=row["key"], uv0_bounds=row["uv0_bounds"])
        for row in primitive_rows
        for part in row["components"]["parts"]
    ]
    body_part = max(all_parts, key=lambda part: part["area_m2"]) if all_parts else None
    native_height_cm = float(ue["ue_cm"]["size"][2]) if ue is not None else 0.0
    target_height_cm = 32.0
    recommended_scale = target_height_cm / native_height_cm if native_height_cm > 1e-9 else None
    scale_plan = {
        "native_height_cm": native_height_cm,
        "recommended_target_height_cm": target_height_cm,
        "recommended_ue_scale": recommended_scale,
        "runtime_reference": "AshCharactersPresentationComponent.LanternTargetHeightCm = 32 cm",
        "target_heights_cm": {str(target): (target / native_height_cm if native_height_cm > 1e-9 else None) for target in (24, 28, 32)},
        "note": "uniform UE scale; recommended 32 cm matches the existing runtime normalization",
    } if ue is not None else None

    def normalized_local(point: np.ndarray) -> list[float] | None:
        if overall_bounds is None or recommended_scale is None:
            return None
        center_x = (overall_bounds[0, 0] + overall_bounds[1, 0]) * 0.5
        center_z = (overall_bounds[0, 2] + overall_bounds[1, 2]) * 0.5
        min_y = overall_bounds[0, 1]
        return [
            float((point[0] - center_x) * 100.0 * recommended_scale),
            float((point[2] - center_z) * 100.0 * recommended_scale),
            float((point[1] - min_y) * 100.0 * recommended_scale - target_height_cm),
        ]

    grip_candidate = None
    handle = body_part if body_part is not None else (handle_parts[0] if handle_parts else None)
    if handle:
        grip_gltf = np.asarray(handle.get("top_center_1cm_gltf_m", handle["top_center_gltf_m"]), dtype=np.float64)
        grip_candidate = {
            "part_index": handle.get("part_index"),
            "bounds_gltf_m": handle["bounds_gltf_m"],
            "method": "top_1cm_band_of_largest_connected_shell" if handle is body_part else "top_metal_component",
            "grip_point_gltf_m": grip_gltf.tolist(),
            "grip_point_ue_cm": [
                100.0 * grip_gltf[0],
                100.0 * grip_gltf[2],
                100.0 * grip_gltf[1],
            ],
            "grip_point_normalized_local_cm": normalized_local(grip_gltf),
            "confidence": "high_for_handle_topology" if handle is body_part else "medium",
        }
    if overall_bounds is not None:
        center_xz = (overall_bounds[0] + overall_bounds[1]) * 0.5
        for row in primitive_rows:
            for part in row["components"]["parts"]:
                if part["part_index"] == 0:
                    continue
                center = np.asarray(part["center_gltf_m"], dtype=np.float64)
                if abs(center[0] - center_xz[0]) <= 0.35 * (overall_bounds[1, 0] - overall_bounds[0, 0]) and abs(center[2] - center_xz[2]) <= 0.35 * (overall_bounds[1, 2] - overall_bounds[0, 2]):
                    wick_parts.append(dict(part, primitive=row["key"]))
        wick_parts.sort(key=lambda p: (p["area_m2"], p["triangles"]))
    source = None
    wick_tip = None
    if light_parts:
        source = np.asarray(light_parts[0]["center_gltf_m"], dtype=np.float64)
    elif wick_parts:
        # The central disconnected candle/wick part is not emissive in the
        # Hyper3D material, but its upper geometric band is the actual wick/flame.
        source = np.asarray(wick_parts[0]["top_center_gltf_m"], dtype=np.float64)
        wick_tip = np.asarray(wick_parts[0]["top_tip_gltf_m"], dtype=np.float64)
    elif glass_parts:
        source = np.asarray(glass_parts[0]["center_gltf_m"], dtype=np.float64)
    elif overall_bounds is not None:
        source = (overall_bounds[0] + overall_bounds[1]) * 0.5
    light_source_normalized = normalized_local(source) if source is not None else None
    probe_source = source.copy() if source is not None else None
    probe_triangles = triangles_all
    probe_material = triangle_material
    wick_excluded = False
    if source is not None and wick_parts:
        wick_bounds = wick_parts[0]["bounds_gltf_m"]
        lo = np.asarray(wick_bounds["min"], dtype=np.float64) - 0.01
        hi = np.asarray(wick_bounds["max"], dtype=np.float64) + 0.01
        centers = triangles_all.mean(axis=1)
        keep = ~np.all((centers >= lo) & (centers <= hi), axis=1)
        probe_triangles = triangles_all[keep]
        probe_material = triangle_material[keep]
        # Probe just above the wick/flame so the candle's own cap cannot block
        # every direction; this is a shell test, not a self-intersection test.
        probe_source[1] += 0.02
        wick_excluded = True
    triangles_meta_material.clear()
    for index, material_index in enumerate(probe_material.tolist()):
        triangles_meta_material[int(index)] = int(material_index)
    shell_probe = ray_blocking(probe_triangles, materials, probe_source, fibonacci_directions(128)) if probe_source is not None else None
    fake_glass_suspected = bool(glass_parts and shell_probe and shell_probe.get("glass_blocked", 0) > 0)
    render_outputs: list[str] = []
    if render_dir is not None and len(triangles_all):
        render_dir.mkdir(parents=True, exist_ok=True)
        for view in ("front", "side", "top"):
            output = render_dir / f"WatchLantern.{view}.png"
            draw_view(triangles_all, triangle_material, materials, view, output, render_size)
            render_outputs.append(str(output))
        section = render_dir / "WatchLantern.section.png"
        draw_section(triangles_all, triangle_material, materials, section, render_size)
        render_outputs.append(str(section))
    return {
        "status": "target_ready",
        **summary,
        "counts": {
            "nodes": len(doc.get("nodes") or []),
            "meshes": len(doc.get("meshes") or []),
            "primitives": len(primitive_rows),
            "triangles": int(sum(row["triangles"] for row in primitive_rows)),
            "materials": len(materials),
            "images": len(doc.get("images") or []),
        },
        "overall_bounds": ue,
        "materials": materials,
        "primitives": primitive_rows,
        "candidates": {
            "light_parts": light_parts[:12],
            "wick_parts": wick_parts[:12],
            "handle_parts": handle_parts[:12],
            "glass_parts": glass_parts[:12],
            "light_source_gltf_m": source.tolist() if source is not None else None,
            "light_source_ue_cm": ([100 * source[0], 100 * source[2], 100 * source[1]] if source is not None else None),
            "light_source_normalized_local_cm": light_source_normalized,
            "wick_tip_gltf_m": wick_tip.tolist() if wick_tip is not None else None,
            "wick_tip_ue_cm": ([100 * wick_tip[0], 100 * wick_tip[2], 100 * wick_tip[1]] if wick_tip is not None else None),
            "grip_candidate": grip_candidate,
            "scale_plan": scale_plan,
            "shell_probe": shell_probe,
            "shell_probe_source_gltf_m": probe_source.tolist() if probe_source is not None else None,
            "shell_probe_excluded_wick": wick_excluded,
            "glass_blocked": bool(shell_probe and shell_probe.get("glass_blocked", 0) > 0),
            "opaque_shell_blocked": bool(shell_probe and shell_probe["blocked"] > 0),
            "fake_glass_suspected": fake_glass_suspected,
            "derived_glb_needed": fake_glass_suspected,
            "glass_materials": [mat for mat in materials if mat["glass_name"] or mat["transmission"] > 0.0],
        },
        "render_outputs": render_outputs,
    }


def draw_view(triangles: np.ndarray, material_indices: np.ndarray, materials: list[dict[str, Any]], view: str, path: Path, size: int = 768) -> None:
    image = Image.new("RGB", (size, size), (20, 22, 25))
    draw = ImageDraw.Draw(image)
    if len(triangles) == 0:
        image.save(path)
        return
    # UE-oriented axes: horizontal x, depth y, vertical z. glTF is x/y-up/z.
    # glTF is x/y-up/z. These are front (x/y), side (z/y), and top (x/z).
    axes = {"front": (0, 1), "side": (2, 1), "top": (0, 2)}
    a, b = axes[view]
    points = triangles.reshape(-1, 3)[:, [a, b]]
    lo = points.min(axis=0)
    hi = points.max(axis=0)
    span = np.maximum(hi - lo, 1e-6)
    scale = (size - 80) / max(span.max(), 1e-6)
    offset = (np.array([size / 2, size / 2]) - (lo + hi) * 0.5 * scale)
    palette = [(190, 180, 155), (110, 145, 175), (205, 120, 70), (120, 190, 140), (210, 210, 210)]
    # Sparse but deterministic triangle-center evidence; wireframe would be
    # unreadable at 180k triangles. Draw all triangle centers with material tint.
    projected = triangles.mean(axis=1)[:, [a, b]] * scale + offset
    if b == 1:
        # PIL y grows down; glTF y is up.
        projected[:, 1] = size - projected[:, 1]
    for index, point in enumerate(projected):
        color = palette[int(material_indices[index] % len(palette))]
        x, y = float(point[0]), float(point[1])
        draw.point((x, y), fill=color)
    draw.text((12, 12), f"WatchLantern {view} / centers={len(projected):,}", fill=(235, 220, 180))
    draw.line((20, size - 24, 20 + 100, size - 24), fill=(220, 190, 120), width=2)
    draw.text((20, size - 42), "100 px", fill=(220, 190, 120))
    image.save(path)


def draw_section(triangles: np.ndarray, material_indices: np.ndarray, materials: list[dict[str, Any]], path: Path, size: int = 768) -> None:
    """CPU slab/section evidence through the middle Y plane (front section)."""
    if len(triangles) == 0:
        Image.new("RGB", (size, size), (20, 22, 25)).save(path)
        return
    lo = triangles.reshape(-1, 3).min(axis=0)
    hi = triangles.reshape(-1, 3).max(axis=0)
    plane = (lo[2] + hi[2]) * 0.5
    a, b = 0, 1
    span = np.maximum(hi[[a, b]] - lo[[a, b]], 1e-6)
    scale = (size - 80) / max(span.max(), 1e-6)
    offset = np.array([size / 2, size / 2]) - (lo[[a, b]] + hi[[a, b]]) * 0.5 * scale
    image = Image.new("RGB", (size, size), (20, 22, 25))
    draw = ImageDraw.Draw(image)
    palette = [(190, 180, 155), (110, 145, 175), (205, 120, 70), (120, 190, 140), (210, 210, 210)]
    selected = 0
    for triangle_index, triangle in enumerate(triangles):
        values = triangle[:, 2] - plane
        if values.min() > 0 or values.max() < 0:
            continue
        section_points = []
        for first, second in ((0, 1), (1, 2), (2, 0)):
            v0, v1 = values[first], values[second]
            if v0 == 0:
                section_points.append(triangle[first])
            if v0 * v1 < 0:
                t = v0 / (v0 - v1)
                section_points.append(triangle[first] + (triangle[second] - triangle[first]) * t)
        if len(section_points) < 2:
            continue
        screen = np.asarray(section_points[:2])[:, [a, b]] * scale + offset
        screen[:, 1] = size - screen[:, 1]
        color = palette[int(material_indices[triangle_index] % len(palette))]
        draw.line((tuple(screen[0]), tuple(screen[1])), fill=color, width=1)
        selected += 1
    draw.text((12, 12), f"WatchLantern center-Z section / plane={plane:.4f} m / hits={selected:,}", fill=(235, 220, 180))
    draw.line((20, size - 24, 20 + 100, size - 24), fill=(220, 190, 120), width=2)
    draw.text((20, size - 42), "100 px", fill=(220, 190, 120))
    image.save(path)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--glb", type=Path, default=DEFAULT_GLB)
    parser.add_argument("--out-dir", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--no-render", action="store_true")
    args = parser.parse_args()
    glb = args.glb if args.glb.is_absolute() else ROOT / args.glb
    out_dir = args.out_dir if args.out_dir.is_absolute() else ROOT / args.out_dir
    out_dir.mkdir(parents=True, exist_ok=True)
    if not glb.is_file():
        report = {
            "status": "target_missing",
            "target": str(glb),
            "message": "WatchLantern.glb is not present; no shape/material or derived artifact was produced.",
        }
        (out_dir / "WatchLantern.inspect.json").write_text(json.dumps(report, indent=2) + "\n")
        print("WATCH_LANTERN_MISSING", glb)
        return 0
    report = inspect_glb(glb, None if args.no_render else out_dir)
    report_path = out_dir / "WatchLantern.inspect.json"
    report_path.write_text(json.dumps(report, indent=2) + "\n")
    print("WATCH_LANTERN_INSPECT_READY", report_path)
    print("bounds_ue_cm", report["overall_bounds"]["ue_cm"] if report["overall_bounds"] else None)
    print("materials", [(m["index"], m["name"], m["alpha_mode"], m["transmission"], m["glass_name"]) for m in report["materials"]])
    print("candidates", {k: v for k, v in report["candidates"].items() if k in ("light_source_ue_cm", "glass_blocked", "shell_probe")})
    if report["render_outputs"]:
        print("CPU_RENDER_READY", report["render_outputs"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
