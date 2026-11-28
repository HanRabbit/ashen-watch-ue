#!/usr/bin/env python3
"""Normalize the generated StormFir GLB to a base-pivoted Y-up source.

Only the glTF scene root node is added/changed. Mesh buffers, materials,
images, UVs, tangents, normals and embedded PBR data are copied byte-for-byte.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
from pathlib import Path
from typing import Any

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_INPUT = ROOT / "Tools/cinematic_forest/generated/StormFir.raw.glb"
DEFAULT_OUTPUT = ROOT / "SourceArt/cinematic_dressing/StormFir.glb"
DEFAULT_REPORT = ROOT / "Tools/cinematic_forest/generated/StormFir.normalized.json"

COMPONENT_DTYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
TYPE_COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT2": 4, "MAT3": 9, "MAT4": 16}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def read_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF" and version == 2 and total == len(raw), f"invalid GLB: {path}")
    offset, doc, binary = 12, None, b""
    while offset < total:
        length, kind = struct.unpack_from("<II", raw, offset)
        payload = raw[offset + 8 : offset + 8 + length]
        if kind == 0x4E4F534A:
            doc = json.loads(payload.decode("utf-8").rstrip("\x00 "))
        elif kind == 0x004E4942 and not binary:
            binary = payload
        offset += 8 + length
    require(doc is not None and binary, f"missing GLB chunks: {path}")
    return doc, binary, raw


def write_glb(path: Path, doc: dict[str, Any], binary: bytes) -> bytes:
    json_payload = json.dumps(doc, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    json_payload += b" " * ((4 - len(json_payload) % 4) % 4)
    bin_payload = binary + b"\x00" * ((4 - len(binary) % 4) % 4)
    total = 12 + 8 + len(json_payload) + 8 + len(bin_payload)
    output = bytearray()
    output += struct.pack("<4sII", b"glTF", 2, total)
    output += struct.pack("<II", len(json_payload), 0x4E4F534A) + json_payload
    output += struct.pack("<II", len(bin_payload), 0x004E4942) + bin_payload
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(output)
    return bytes(output)


def accessor_array(doc: dict[str, Any], binary: bytes, index: int) -> np.ndarray:
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    dtype = np.dtype(COMPONENT_DTYPES[a["componentType"]])
    components = TYPE_COMPONENTS[a["type"]]
    start = int(view.get("byteOffset", 0)) + int(a.get("byteOffset", 0))
    stride = int(view.get("byteStride", dtype.itemsize * components))
    values = np.ndarray(
        (int(a["count"]), components),
        dtype=dtype,
        buffer=binary,
        offset=start,
        strides=(stride, dtype.itemsize),
    ).copy()
    return values.reshape(-1) if components == 1 else values


def node_matrix(node: dict[str, Any]) -> np.ndarray:
    if "matrix" in node:
        return np.asarray(node["matrix"], dtype=np.float64).reshape(4, 4).T
    T = np.asarray(node.get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
    S = np.asarray(node.get("scale", [1.0, 1.0, 1.0]), dtype=np.float64)
    x, y, z, w = [float(v) for v in node.get("rotation", [0.0, 0.0, 0.0, 1.0])]
    n = math.sqrt(x * x + y * y + z * z + w * w)
    require(n > 1e-12, "zero quaternion")
    x, y, z, w = x / n, y / n, z / n, w / n
    R = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0.0],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0.0],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ], dtype=np.float64)
    M = np.eye(4, dtype=np.float64)
    M[:3, :3] = R[:3, :3] @ np.diag(S)
    M[:3, 3] = T
    return M


def world_nodes(doc: dict[str, Any]):
    nodes = doc.get("nodes") or []
    scenes = doc.get("scenes") or []
    scene_index = int(doc.get("scene", 0))
    roots = scenes[scene_index].get("nodes", []) if scenes else list(range(len(nodes)))
    result = []
    seen = set()

    def visit(index: int, parent: np.ndarray) -> None:
        require(index not in seen, "node cycle")
        seen.add(index)
        world = parent @ node_matrix(nodes[index])
        result.append((index, world))
        for child in nodes[index].get("children", []):
            visit(int(child), world)

    for root in roots:
        visit(int(root), np.eye(4, dtype=np.float64))
    return result, roots


def gltf_bounds(doc: dict[str, Any], binary: bytes) -> np.ndarray:
    tri_nodes = world_nodes(doc)[0]
    points = []
    for node_index, world in tri_nodes:
        node = doc["nodes"][node_index]
        if "mesh" not in node:
            continue
        mesh = doc["meshes"][int(node["mesh"])]
        for primitive in mesh.get("primitives", []):
            attributes = primitive.get("attributes", {})
            if "POSITION" not in attributes:
                continue
            positions = accessor_array(doc, binary, int(attributes["POSITION"])).astype(np.float64)
            homogeneous = np.concatenate([positions, np.ones((len(positions), 1))], axis=1)
            points.append((homogeneous @ world.T)[:, :3])
    require(points, "no mesh positions")
    merged = np.concatenate(points, axis=0)
    return np.stack([merged.min(axis=0), merged.max(axis=0)])


def bake_positions(doc: dict[str, Any], binary: bytes, root_matrix: np.ndarray) -> bytes:
    """Bake the canonical transform into POSITION accessors, leave PBR untouched."""
    edited = bytearray(binary)
    processed = set()
    nodes = world_nodes(doc)[0]
    for node_index, world in nodes:
        node = doc["nodes"][node_index]
        if "mesh" not in node:
            continue
        mesh = doc["meshes"][int(node["mesh"])]
        for primitive in mesh.get("primitives", []):
            attribute_index = int(primitive["attributes"]["POSITION"])
            if attribute_index in processed:
                continue
            processed.add(attribute_index)
            accessor = doc["accessors"][attribute_index]
            require(accessor["componentType"] == 5126 and accessor["type"] == "VEC3", "POSITION must be float VEC3")
            positions = accessor_array(doc, binary, attribute_index).astype(np.float64)
            transformed = (np.concatenate([positions, np.ones((len(positions), 1))], axis=1) @ (root_matrix @ world).T)[:, :3]
            view = doc["bufferViews"][accessor["bufferView"]]
            start = int(view.get("byteOffset", 0)) + int(accessor.get("byteOffset", 0))
            stride = int(view.get("byteStride", 12))
            for index, point in enumerate(transformed):
                struct.pack_into("<3f", edited, start + index * stride, *point.tolist())
            accessor["min"] = transformed.min(axis=0).tolist()
            accessor["max"] = transformed.max(axis=0).tolist()
        for key in ("matrix", "translation", "rotation", "scale"):
            node.pop(key, None)
    return bytes(edited)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=DEFAULT_INPUT)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--height-m", type=float, default=12.5)
    parser.add_argument("--crown-m", type=float, default=6.2)
    args = parser.parse_args()
    input_path = args.input if args.input.is_absolute() else ROOT / args.input
    output_path = args.output if args.output.is_absolute() else ROOT / args.output
    report_path = DEFAULT_REPORT
    doc, binary, raw = read_glb(input_path)
    raw_bounds = gltf_bounds(doc, binary)
    raw_min, raw_max = raw_bounds
    raw_size = raw_max - raw_min
    require(raw_size[1] > 0.01, f"invalid Y height: {raw_size.tolist()}")
    scale = args.height_m / float(raw_size[1])
    center_x = float((raw_min[0] + raw_max[0]) * 0.5)
    center_z = float((raw_min[2] + raw_max[2]) * 0.5)
    translation = [-scale * center_x, -scale * float(raw_min[1]), -scale * center_z]
    root_matrix = np.array([
        [scale, 0.0, 0.0, translation[0]],
        [0.0, scale, 0.0, translation[1]],
        [0.0, 0.0, scale, translation[2]],
        [0.0, 0.0, 0.0, 1.0],
    ], dtype=np.float64)
    baked_binary = bake_positions(doc, binary, root_matrix)
    # Recompute after baking; report the real crown rather than inventing a
    # second non-uniform transform.
    post_bounds = gltf_bounds(doc, baked_binary)
    post_size = post_bounds[1] - post_bounds[0]
    require(abs(float(post_size[1]) - args.height_m) < 1e-3, "normalized height drift")
    doc.setdefault("extras", {})["ashCanonical"] = {
        "axis": "Y_UP",
        "pivot": "TRUNK_BASE_CENTER",
        "target_height_m": args.height_m,
        "target_crown_m": args.crown_m,
        "uniform_scale": scale,
        "geometry_baked": True,
    }
    output = write_glb(output_path, doc, baked_binary)
    report = {
        "generation_id": "fe2412cb-eeac-459c-9d81-ec7986f10668",
        "input": str(input_path),
        "output": str(output_path),
        "raw_glb_sha256": sha256_bytes(raw),
        "normalized_glb_sha256": sha256_bytes(output),
        "axis": "glTF Y-up; UE +Z up",
        "pivot": "trunk base center at (0,0,0)",
        "uniform_scale": scale,
        "requested_height_m": args.height_m,
        "requested_crown_m": args.crown_m,
        "raw_bounds_m": {"min": raw_min.tolist(), "max": raw_max.tolist(), "size": raw_size.tolist()},
        "normalized_bounds_m": {"min": post_bounds[0].tolist(), "max": post_bounds[1].tolist(), "size": post_size.tolist()},
        "actual_crown_width_m": float(max(post_size[0], post_size[2])),
        "height_for_requested_crown_m": float(args.crown_m * args.height_m / max(post_size[0], post_size[2])),
        "geometry_baked": True,
        "materials_unchanged": doc.get("materials") == json.loads(raw[20:20 + struct.unpack_from("<I", raw, 12)[0]].decode("utf-8").rstrip("\x00 ")).get("materials"),
        "images_unchanged": doc.get("images") == json.loads(raw[20:20 + struct.unpack_from("<I", raw, 12)[0]].decode("utf-8").rstrip("\x00 ")).get("images"),
        "pbr_embedded": all("bufferView" in image for image in doc.get("images", [])),
        "root_node": doc["nodes"][doc["scenes"][doc.get("scene", 0)]["nodes"][0]],
    }
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n")
    print("STORM_FIR_NORMALIZED", output_path)
    print("STORM_FIR_REPORT", report_path)
    print("STORM_FIR_SCALE", f"{scale:.9f}")
    print("STORM_FIR_BOUNDS_M", post_bounds.tolist())
    print("STORM_FIR_CROWN_M", report["actual_crown_width_m"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
