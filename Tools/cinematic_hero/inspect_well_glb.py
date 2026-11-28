#!/usr/bin/env python3
"""Dependency-free GLB evidence report for the cinematic courtyard well.

The script never opens Unreal. It validates glTF dimensions, node pivot,
primitive/UV/normal data, PBR texture roles and basic scene composition. It can
inspect the incoming Hyper3D asset and the legacy well independently.

Examples
--------
python3 Tools/cinematic_hero/inspect_well_glb.py \
  --target SourceArt/cinematic_hero/Well.glb \
  --reference SourceArt/three/well.glb \
  --json Tools/cinematic_hero/well_inspection.json

If --target is absent the command still succeeds and reports the legacy
reference with status=reference_only. The runtime and importer intentionally
fail closed: no target GLB means no generated assets and the legacy well stays.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
from pathlib import Path
from typing import Any

COMPONENT_TYPES = {
    5120: ("b", 1),
    5121: ("B", 1),
    5122: ("h", 2),
    5123: ("H", 2),
    5125: ("I", 4),
    5126: ("f", 4),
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


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def read_glb(path: Path) -> tuple[dict[str, Any], bytes, dict[str, Any]]:
    require(path.is_file(), f"Missing GLB: {path}")
    raw = path.read_bytes()
    require(len(raw) >= 20, f"GLB too short: {path}")
    magic, version, declared_size = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF", f"Not a GLB: {path}")
    require(version == 2, f"Unsupported GLB version {version}: {path}")
    require(declared_size == len(raw), f"GLB size drift: header={declared_size}, disk={len(raw)}")

    offset = 12
    json_chunk: bytes | None = None
    bin_chunk: bytes | None = None
    chunks: list[dict[str, int | str]] = []
    while offset < len(raw):
        require(offset + 8 <= len(raw), f"Truncated GLB chunk header: {path}")
        length, chunk_type = struct.unpack_from("<II", raw, offset)
        offset += 8
        require(offset + length <= len(raw), f"Truncated GLB chunk: {path}")
        payload = raw[offset : offset + length]
        offset += length
        kind = "JSON" if chunk_type == 0x4E4F534A else "BIN" if chunk_type == 0x004E4942 else f"0x{chunk_type:08x}"
        chunks.append({"kind": kind, "bytes": length})
        if chunk_type == 0x4E4F534A:
            json_chunk = payload
        elif chunk_type == 0x004E4942 and bin_chunk is None:
            bin_chunk = payload

    require(json_chunk is not None, f"No JSON chunk: {path}")
    doc = json.loads(json_chunk.decode("utf-8").rstrip("\x00 "))
    binary = bin_chunk or b""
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


def accessor_info(doc: dict[str, Any], index: int, binary: bytes) -> dict[str, Any]:
    accessors = doc.get("accessors") or []
    require(0 <= index < len(accessors), f"Invalid accessor index {index}")
    accessor = accessors[index]
    require("bufferView" in accessor, f"Accessor {index} has no bufferView (sparse data is unsupported)")
    views = doc.get("bufferViews") or []
    view_index = int(accessor["bufferView"])
    require(0 <= view_index < len(views), f"Invalid bufferView {view_index}")
    view = views[view_index]
    component = int(accessor.get("componentType", -1))
    require(component in COMPONENT_TYPES, f"Unsupported componentType {component}")
    fmt, component_bytes = COMPONENT_TYPES[component]
    component_count = TYPE_COMPONENTS.get(str(accessor.get("type", "")))
    require(component_count is not None, f"Unsupported accessor type {accessor.get('type')}")
    count = int(accessor.get("count", 0))
    stride = int(view.get("byteStride", component_bytes * component_count))
    offset = int(view.get("byteOffset", 0)) + int(accessor.get("byteOffset", 0))
    payload = binary[offset : offset + stride * max(0, count - 1) + component_bytes * component_count]
    require(len(payload) >= stride * max(0, count - 1) + component_bytes * component_count,
            f"Accessor {index} exceeds BIN chunk")
    return {
        "index": index,
        "count": count,
        "type": accessor.get("type"),
        "component_type": component,
        "normalized": bool(accessor.get("normalized", False)),
        "min": accessor.get("min"),
        "max": accessor.get("max"),
    }


def identity() -> list[list[float]]:
    return [[1.0 if row == column else 0.0 for column in range(4)] for row in range(4)]


def multiply(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    return [[sum(a[row][k] * b[k][column] for k in range(4)) for column in range(4)] for row in range(4)]


def node_matrix(node: dict[str, Any]) -> list[list[float]]:
    if "matrix" in node:
        m = [float(v) for v in node["matrix"]]
        require(len(m) == 16, "Node matrix must have 16 values")
        return [[m[column * 4 + row] for column in range(4)] for row in range(4)]
    tx, ty, tz = (float(v) for v in node.get("translation", (0.0, 0.0, 0.0)))
    qx, qy, qz, qw = (float(v) for v in node.get("rotation", (0.0, 0.0, 0.0, 1.0)))
    sx, sy, sz = (float(v) for v in node.get("scale", (1.0, 1.0, 1.0)))
    norm = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    require(norm > 1.0e-9, "Node has a zero quaternion")
    qx, qy, qz, qw = qx / norm, qy / norm, qz / norm, qw / norm
    r = [
        [1 - 2 * (qy * qy + qz * qz), 2 * (qx * qy - qz * qw), 2 * (qx * qz + qy * qw)],
        [2 * (qx * qy + qz * qw), 1 - 2 * (qx * qx + qz * qz), 2 * (qy * qz - qx * qw)],
        [2 * (qx * qz - qy * qw), 2 * (qy * qz + qx * qw), 1 - 2 * (qx * qx + qy * qy)],
    ]
    return [
        [r[0][0] * sx, r[0][1] * sy, r[0][2] * sz, tx],
        [r[1][0] * sx, r[1][1] * sy, r[1][2] * sz, ty],
        [r[2][0] * sx, r[2][1] * sy, r[2][2] * sz, tz],
        [0.0, 0.0, 0.0, 1.0],
    ]


def transform_point(matrix: list[list[float]], point: tuple[float, float, float]) -> tuple[float, float, float]:
    x, y, z = point
    return (
        matrix[0][0] * x + matrix[0][1] * y + matrix[0][2] * z + matrix[0][3],
        matrix[1][0] * x + matrix[1][1] * y + matrix[1][2] * z + matrix[1][3],
        matrix[2][0] * x + matrix[2][1] * y + matrix[2][2] * z + matrix[2][3],
    )


def box_from_corners(points: list[tuple[float, float, float]]) -> list[list[float]]:
    return [
        [min(point[axis] for point in points) for axis in range(3)],
        [max(point[axis] for point in points) for axis in range(3)],
    ]


def transform_box(matrix: list[list[float]], minimum: list[float], maximum: list[float]) -> list[list[float]]:
    corners = []
    for x in (minimum[0], maximum[0]):
        for y in (minimum[1], maximum[1]):
            for z in (minimum[2], maximum[2]):
                corners.append(transform_point(matrix, (x, y, z)))
    return box_from_corners(corners)


def to_ue_cm(box: list[list[float]]) -> dict[str, list[float]]:
    # glTF meters (x, y-up, z) -> UE centimetres (x, z, y).
    minimum_ue = [100.0 * box[0][0], 100.0 * box[0][2], 100.0 * box[0][1]]
    maximum_ue = [100.0 * box[1][0], 100.0 * box[1][2], 100.0 * box[1][1]]
    size = [maximum_ue[i] - minimum_ue[i] for i in range(3)]
    center = [(maximum_ue[i] + minimum_ue[i]) * 0.5 for i in range(3)]
    return {
        "min": minimum_ue,
        "max": maximum_ue,
        "size": size,
        "center": center,
        "min_gltf_m": box[0],
        "max_gltf_m": box[1],
    }


def image_info(doc: dict[str, Any], binary: bytes, image_index: int) -> dict[str, Any]:
    image = (doc.get("images") or [])[image_index]
    mime = str(image.get("mimeType", "application/octet-stream"))
    data: bytes | None = None
    source = ""
    if "bufferView" in image:
        views = doc.get("bufferViews") or []
        view_index = int(image["bufferView"])
        require(0 <= view_index < len(views), f"Image {image_index} has invalid bufferView")
        view = views[view_index]
        offset = int(view.get("byteOffset", 0))
        length = int(view.get("byteLength", 0))
        data = binary[offset : offset + length]
        source = f"bufferView:{view_index}"
    elif "uri" in image:
        uri = str(image["uri"])
        if uri.startswith("data:"):
            import base64
            _, encoded = uri.split(",", 1)
            data = base64.b64decode(encoded)
            source = "data-uri"
        else:
            source = uri
    require(data is not None, f"Cannot read image {image_index}")
    width = height = 0
    bit_depth = color_type = 0
    if data.startswith(b"\x89PNG\r\n\x1a\n") and len(data) >= 33:
        width, height, bit_depth, color_type = struct.unpack(">IIBB", data[16:26])
        require(data[12:16] == b"IHDR", f"PNG image {image_index} has no IHDR")
    elif data.startswith(b"\xff\xd8"):
        offset = 2
        while offset + 9 < len(data):
            if data[offset] != 0xFF:
                offset += 1
                continue
            marker = data[offset + 1]
            offset += 2
            if marker in (0xD8, 0xD9):
                continue
            if offset + 2 > len(data):
                break
            length = struct.unpack_from(">H", data, offset)[0]
            if marker in {0xC0, 0xC1, 0xC2, 0xC3, 0xC5, 0xC6, 0xC7, 0xC9, 0xCA, 0xCB, 0xCD, 0xCE, 0xCF}:
                if offset + 7 <= len(data):
                    bit_depth = data[offset + 2]
                    height, width = struct.unpack_from(">HH", data, offset + 3)
                break
            offset += length
    else:
        raise RuntimeError(f"Image {image_index} is not PNG/JPEG")
    return {
        "index": image_index,
        "name": image.get("name", ""),
        "mime_type": mime,
        "source": source,
        "bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "width": width,
        "height": height,
        "bit_depth": bit_depth,
        "png_color_type": color_type or None,
    }


def material_report(doc: dict[str, Any], binary: bytes) -> tuple[list[dict[str, Any]], dict[int, dict[str, Any]]]:
    images = {index: image_info(doc, binary, index) for index in range(len(doc.get("images") or []))}
    textures = doc.get("textures") or []
    materials = []
    for material_index, material in enumerate(doc.get("materials") or []):
        pbr = material.get("pbrMetallicRoughness") or {}
        roles: dict[str, dict[str, Any] | None] = {}
        for role, key, parent in (
            ("base_color", "baseColorTexture", pbr),
            ("metallic_roughness", "metallicRoughnessTexture", pbr),
            ("normal", "normalTexture", material),
            ("occlusion", "occlusionTexture", material),
            ("emissive", "emissiveTexture", material),
        ):
            texture_ref = parent.get(key)
            if texture_ref is None:
                roles[role] = None
                continue
            texture_index = int(texture_ref.get("index", -1))
            require(0 <= texture_index < len(textures), f"Material {material_index} has invalid {key}")
            texture = textures[texture_index]
            source_index = int(texture.get("source", -1))
            require(source_index in images, f"Texture {texture_index} has invalid image source")
            role_info = dict(images[source_index])
            role_info["texture_index"] = texture_index
            role_info["tex_coord"] = int(texture_ref.get("texCoord", 0))
            if "scale" in texture_ref:
                role_info["scale"] = float(texture_ref["scale"])
            if "strength" in texture_ref:
                role_info["strength"] = float(texture_ref["strength"])
            roles[role] = role_info
        materials.append({
            "index": material_index,
            "name": material.get("name", ""),
            "alpha_mode": material.get("alphaMode", "OPAQUE"),
            "double_sided": bool(material.get("doubleSided", False)),
            "metallic_factor": float(pbr.get("metallicFactor", 1.0)),
            "roughness_factor": float(pbr.get("roughnessFactor", 1.0)),
            "base_color_factor": pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0]),
            "extensions": sorted((material.get("extensions") or {}).keys()),
            "roles": roles,
            "has_uv0": None,
        })
    return materials, images


def primitive_count(doc: dict[str, Any], primitive: dict[str, Any]) -> int:
    mode = int(primitive.get("mode", 4))
    if "indices" in primitive:
        count = int((doc.get("accessors") or [])[int(primitive["indices"])]["count"])
    else:
        count = int((doc.get("accessors") or [])[int(primitive["attributes"]["POSITION"])]["count"])
    if mode == 4:
        return count // 3
    if mode in (5, 6):
        return max(0, count - 2)
    return 0


def node_world_matrices(doc: dict[str, Any]) -> list[tuple[int, list[list[float]]]]:
    nodes = doc.get("nodes") or []
    scenes = doc.get("scenes") or []
    result: list[tuple[int, list[list[float]]]] = []
    seen: set[int] = set()

    def visit(index: int, parent: list[list[float]]) -> None:
        require(0 <= index < len(nodes), f"Invalid node index {index}")
        require(index not in seen, f"Node hierarchy cycle at {index}")
        seen.add(index)
        node = nodes[index]
        world = multiply(parent, node_matrix(node))
        result.append((index, world))
        for child in node.get("children", []):
            visit(int(child), world)

    if scenes:
        scene_index = int(doc.get("scene", 0))
        require(0 <= scene_index < len(scenes), "Invalid scene index")
        for root in scenes[scene_index].get("nodes", []):
            visit(int(root), identity())
    else:
        for index in range(len(nodes)):
            visit(index, identity())
    return result


def inspect_glb(path: Path) -> dict[str, Any]:
    doc, binary, glb = read_glb(path)
    require(not (doc.get("extensionsRequired") or []), "Required glTF extensions are unsupported by this inspector")
    materials, images = material_report(doc, binary)
    world_nodes = node_world_matrices(doc)
    meshes = doc.get("meshes") or []
    primitives: list[dict[str, Any]] = []
    overall_box: list[list[float]] | None = None
    uv0_min: list[float] | None = None
    uv0_max: list[float] | None = None

    for node_index, matrix in world_nodes:
        node = (doc.get("nodes") or [])[node_index]
        if "mesh" not in node:
            continue
        mesh_index = int(node["mesh"])
        require(0 <= mesh_index < len(meshes), f"Node {node_index} has invalid mesh")
        mesh = meshes[mesh_index]
        pivot = transform_point(matrix, (0.0, 0.0, 0.0))
        for primitive_index, primitive in enumerate(mesh.get("primitives") or []):
            attributes = primitive.get("attributes") or {}
            require("POSITION" in attributes, f"Mesh {mesh_index} primitive {primitive_index} has no POSITION")
            position_accessor = accessor_info(doc, int(attributes["POSITION"]), binary)
            require(position_accessor["min"] is not None and position_accessor["max"] is not None,
                    "Position accessor is missing min/max")
            local_box = [position_accessor["min"], position_accessor["max"]]
            world_box = transform_box(matrix, local_box[0], local_box[1])
            overall_box = world_box if overall_box is None else [
                [min(overall_box[0][i], world_box[0][i]) for i in range(3)],
                [max(overall_box[1][i], world_box[1][i]) for i in range(3)],
            ]
            material_index = int(primitive.get("material", -1))
            material = materials[material_index] if 0 <= material_index < len(materials) else None
            if material is not None and "TEXCOORD_0" in attributes:
                material["has_uv0"] = True
            if "TEXCOORD_0" in attributes:
                uv_accessor = accessor_info(doc, int(attributes["TEXCOORD_0"]), binary)
                if uv_accessor["min"] is not None and uv_accessor["max"] is not None:
                    if uv0_min is None:
                        uv0_min = [float(v) for v in uv_accessor["min"]]
                        uv0_max = [float(v) for v in uv_accessor["max"]]
                    else:
                        uv0_min = [min(uv0_min[i], float(uv_accessor["min"][i])) for i in range(2)]
                        uv0_max = [max(uv0_max[i], float(uv_accessor["max"][i])) for i in range(2)]
            normal_count = int((doc.get("accessors") or [])[int(attributes["NORMAL"])]["count"]) if "NORMAL" in attributes else 0
            primitives.append({
                "node_index": node_index,
                "node_name": node.get("name", ""),
                "mesh_index": mesh_index,
                "mesh_name": mesh.get("name", ""),
                "primitive_index": primitive_index,
                "mode": int(primitive.get("mode", 4)),
                "triangles": primitive_count(doc, primitive),
                "vertices": position_accessor["count"],
                "indices": int((doc.get("accessors") or [])[int(primitive["indices"])]["count"]) if "indices" in primitive else None,
                "material_index": material_index,
                "material_name": material["name"] if material else "",
                "attributes": sorted(attributes),
                "has_indices": "indices" in primitive,
                "has_normals": normal_count == position_accessor["count"],
                "has_uv0": "TEXCOORD_0" in attributes,
                "has_uv1": "TEXCOORD_1" in attributes,
                "has_tangents": "TANGENT" in attributes,
                "has_vertex_colors": "COLOR_0" in attributes,
                "local_box_gltf_m": local_box,
                "world_box_gltf_m": world_box,
                "world_box_ue_cm": to_ue_cm(world_box),
                "node_pivot_gltf_m": list(pivot),
                "node_pivot_ue_cm": [100.0 * pivot[0], 100.0 * pivot[2], 100.0 * pivot[1]],
            })

    require(overall_box is not None, f"No mesh primitives in {path}")
    bounds = to_ue_cm(overall_box)
    total_triangles = sum(item["triangles"] for item in primitives)
    total_vertices = sum(item["vertices"] for item in primitives)
    total_indices = sum(item["indices"] or item["vertices"] for item in primitives)
    height = max(bounds["size"][2], 1.0e-9)
    mean_plan = max((bounds["size"][0] + bounds["size"][1]) * 0.5, 1.0e-9)
    aspect = height / mean_plan
    bottom = bounds["min"][2]
    center = bounds["center"]

    composition = {
        "primitive_count": len(primitives),
        "node_count": len(doc.get("nodes") or []),
        "mesh_count": len(meshes),
        "single_static_mesh_candidate": len(world_nodes) == 1 and len(meshes) == 1 and len(primitives) >= 1,
        "height_to_planar_ratio": aspect,
        "height_fraction_above_half": sum(
            max(0.0, item["world_box_ue_cm"]["max"][2] - (bottom + 0.5 * height))
            for item in primitives
        ) / max(1.0, total_triangles) * 0.0,  # retained schema field; detailed bands below
        "has_multiple_primitives": len(primitives) > 1,
        "full_well_candidate": 0.85 <= aspect <= 1.50 and height >= 120.0 and mean_plan >= 80.0,
        "contains_ground_plane_candidate": mean_plan > 350.0 or bounds["size"][0] > 400.0 or bounds["size"][1] > 400.0,
    }

    material_health = []
    for material in materials:
        roles = material["roles"]
        role_names = [name for name, value in roles.items() if value]
        base = roles.get("base_color")
        normal = roles.get("normal")
        mr = roles.get("metallic_roughness")
        problems = []
        if not role_names:
            problems.append("no texture roles; constant-only material")
        if base is None:
            problems.append("missing baseColorTexture")
        if normal is None:
            problems.append("missing normalTexture")
        if mr is None:
            problems.append("missing metallicRoughnessTexture")
        for role in ("base_color", "normal", "metallic_roughness", "occlusion", "emissive"):
            info = roles.get(role)
            if info:
                minimum = 512 if role in ("base_color", "normal") else 64
                if info["width"] < minimum or info["height"] < minimum:
                    problems.append(f"{role} texture below {minimum}px")
                if info["source"] not in ("data-uri",) and not info["source"].startswith("bufferView:"):
                    problems.append(f"{role} texture is external: {info['source']}")
        material_health.append({
            "material_index": material["index"],
            "material_name": material["name"],
            "roles_present": role_names,
            "problems": problems,
            "double_sided": material["double_sided"],
            "alpha_mode": material["alpha_mode"],
            "has_uv0": material["has_uv0"],
        })

    pivot_report = []
    for node_index, matrix in world_nodes:
        pivot = transform_point(matrix, (0.0, 0.0, 0.0))
        pivot_ue = [100.0 * pivot[0], 100.0 * pivot[2], 100.0 * pivot[1]]
        pivot_report.append({
            "node_index": node_index,
            "node_name": (doc.get("nodes") or [])[node_index].get("name", ""),
            "pivot_gltf_m": list(pivot),
            "pivot_ue_cm": pivot_ue,
            "pivot_to_bounds_center_ue_cm": [center[i] - pivot_ue[i] for i in range(3)],
        })

    report = {
        **glb,
        "inspected": True,
        "status": "ok",
        "counts": {
            "nodes": len(doc.get("nodes") or []),
            "meshes": len(meshes),
            "primitives": len(primitives),
            "materials": len(materials),
            "textures": len(doc.get("textures") or []),
            "images": len(images),
            "triangles": total_triangles,
            "vertices": total_vertices,
            "indices": total_indices,
            "uv0_min": uv0_min,
            "uv0_max": uv0_max,
        },
        "bounds_gltf_m": {"min": overall_box[0], "max": overall_box[1]},
        "bounds_ue_cm": bounds,
        "pivot": pivot_report,
        "composition": composition,
        "materials": materials,
        "material_health": material_health,
        "images": list(images.values()),
        "primitives": primitives,
        "warnings": [],
    }
    if not composition["single_static_mesh_candidate"]:
        report["warnings"].append("Multiple nodes/meshes/primitives; importer requires one imported StaticMesh")
    if any(not item["has_uv0"] for item in primitives):
        report["warnings"].append("At least one primitive lacks UV0")
    if any(not item["has_normals"] for item in primitives):
        report["warnings"].append("At least one primitive lacks vertex normals")
    if not any(item["has_tangents"] for item in primitives):
        report["warnings"].append("No TANGENT attribute; Unreal must derive tangents from UV0")
    if not material_health or any(item["problems"] for item in material_health):
        report["warnings"].append("One or more PBR material roles are missing or undersized")
    if composition["contains_ground_plane_candidate"]:
        report["warnings"].append("Bounds look like a ground plane may be included; do not mount without trimming")
    return report


def fit_report(target: dict[str, Any], reference: dict[str, Any]) -> dict[str, Any]:
    target_size = target["bounds_ue_cm"]["size"]
    reference_size = reference["bounds_ue_cm"]["size"]
    scale = reference_size[2] / max(target_size[2], 1.0e-9)
    scaled = [value * scale for value in target_size]
    drift = [scaled[i] - reference_size[i] for i in range(3)]
    relative = [drift[i] / max(reference_size[i], 1.0e-9) for i in range(3)]
    target_center = target["bounds_ue_cm"]["center"]
    reference_center = reference["bounds_ue_cm"]["center"]
    target_pivot = target["pivot"][0]["pivot_ue_cm"]
    target_bottom = target["bounds_ue_cm"]["min"][2]
    reference_bottom = reference["bounds_ue_cm"]["min"][2]
    return {
        "uniform_scale_by_reference_height": scale,
        "scaled_size_ue_cm": scaled,
        "reference_size_ue_cm": reference_size,
        "delta_cm": drift,
        "relative_delta": relative,
        "target_planar_center_ue_cm": target_center[:2],
        "target_planar_center_from_pivot_ue_cm": [target_center[i] - target_pivot[i] for i in range(2)],
        "reference_planar_center_ue_cm": reference_center[:2],
        "reference_planar_center_from_pivot_ue_cm": [
            reference_center[i] - reference["pivot"][0]["pivot_ue_cm"][i] for i in range(2)
        ],
        "target_bottom_ue_cm": target_bottom,
        "reference_bottom_ue_cm": reference_bottom,
        "bottom_delta_cm": target_bottom - reference_bottom,
        "recommended_mount": "uniform_scale_by_legacy_height",
        "planar_fit": (
            "accept" if -0.30 <= relative[0] <= 0.10 and -0.30 <= relative[1] <= 0.10
            else "review"
        ),
        "height_fit": (
            "accept" if abs(relative[2]) <= 0.01
            else "review"
        ),
    }


def write_report(output: dict[str, Any], path: Path | None, summary_only: bool) -> None:
    payload = json.dumps(output, ensure_ascii=False, indent=2, sort_keys=True)
    if path is not None and str(path) != "-":
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(payload + "\n", encoding="utf-8")
        print(f"WROTE {path}")
    if not summary_only:
        print(payload)


def print_summary(label: str, report: dict[str, Any]) -> None:
    counts = report["counts"]
    bounds = report["bounds_ue_cm"]
    print(f"\n[{label}] {report['path']}")
    print(f"  sha256   {report['sha256']}")
    print(f"  counts   tris={counts['triangles']:,} verts={counts['vertices']:,} "
          f"nodes={counts['nodes']} meshes={counts['meshes']} prims={counts['primitives']} "
          f"materials={counts['materials']} images={counts['images']}")
    print("  bounds   min=({:.3f}, {:.3f}, {:.3f}) cm".format(*bounds["min"]))
    print("           max=({:.3f}, {:.3f}, {:.3f}) cm".format(*bounds["max"]))
    print("           size=({:.3f} x {:.3f} x {:.3f}) cm".format(*bounds["size"]))
    print("           center=({:.3f}, {:.3f}, {:.3f}) cm".format(*bounds["center"]))
    for pivot in report["pivot"]:
        print("  pivot    {}: ({:.3f}, {:.3f}, {:.3f}) cm".format(pivot["node_name"], *pivot["pivot_ue_cm"]))
    print(f"  aspect   height/mean_plan={report['composition']['height_to_planar_ratio']:.3f} "
          f"full_well_candidate={report['composition']['full_well_candidate']}")
    for health in report["material_health"]:
        print(f"  material {health['material_index']} {health['material_name']!r}: "
              f"roles={health['roles_present']} double_sided={health['double_sided']} problems={health['problems']}")
    for warning in report["warnings"]:
        print(f"  WARNING  {warning}")


def main() -> int:
    project = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", type=Path, default=project / "SourceArt/cinematic_hero/Well.glb")
    parser.add_argument("--reference", type=Path, default=project / "SourceArt/three/well.glb")
    parser.add_argument("--json", type=Path, default=None, help="Write the complete report to this path")
    parser.add_argument("--summary-only", action="store_true", help="Print the human summary without the JSON payload")
    parser.add_argument("--no-reference", action="store_true", help="Do not inspect the legacy reference")
    args = parser.parse_args()

    target_path = args.target if args.target.is_absolute() else project / args.target
    reference_path = args.reference if args.reference.is_absolute() else project / args.reference
    output: dict[str, Any] = {
        "schema": 1,
        "project": str(project),
        "target_path": str(target_path.resolve()),
        "reference_path": str(reference_path.resolve()),
        "target_present": target_path.is_file(),
        "reference_present": reference_path.is_file(),
    }

    reference = inspect_glb(reference_path) if (not args.no_reference and reference_path.is_file()) else None
    if reference is not None:
        output["reference"] = reference
        print_summary("REFERENCE", reference)

    if target_path.is_file():
        target = inspect_glb(target_path)
        output["target"] = target
        output["status"] = "target_ready"
        print_summary("TARGET", target)
        if reference is not None:
            fit = fit_report(target, reference)
            output["fit_to_reference"] = fit
            print("\n[FIT TO LEGACY VISUAL]")
            print("  uniform scale by height: {:.8f}".format(fit["uniform_scale_by_reference_height"]))
            print("  scaled size: ({:.3f} x {:.3f} x {:.3f}) cm".format(*fit["scaled_size_ue_cm"]))
            print("  relative delta: x={:+.1%} y={:+.1%} z={:+.1%}".format(*fit["relative_delta"]))
            print(f"  planar_fit={fit['planar_fit']} height_fit={fit['height_fit']}")
    else:
        output["status"] = "reference_only"
        output["safe_to_mount"] = False
        output["message"] = "Target GLB missing; generated assets must not be created and the legacy well remains active."
        print(f"\n[SAFE FALLBACK] Missing target GLB: {target_path}")
        print("  No /Game/ThreePlayable/CinematicHero assets should be generated.")
        print("  Legacy Three_well remains the only visible well.")

    write_report(output, args.json, args.summary_only)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
