#!/usr/bin/env python3
"""Remove only the old distant KEEP cluster from Scenery.glb.

Offline only: reads SourceArt/three/scenery/Scenery.glb, keeps every triangle
outside the connected-component KEEP gate, and writes a three-mesh GLB plus a
manifest under Tools/cinematic_keep/generated. No Unreal process is started.

The source is a y-up Three GLB. The old keep is the isolated high cluster at
source x>=80 m, z>=55 m; the secondary pass village/ruined towers are at z<=0
and remain intact. The output keeps original POSITION/NORMAL/TEXCOORD/COLOR
accessors by reference and adds only new index accessors.
"""
from __future__ import annotations

import hashlib
import json
import math
import struct
from pathlib import Path

import numpy as np

PROJECT = Path(__file__).resolve().parents[2]
SOURCE = PROJECT / "SourceArt/three/scenery/Scenery.glb"
OUT_DIR = Path(__file__).resolve().parent / "generated"
OUT_GLB = OUT_DIR / "SceneryKeepCut.glb"
OUT_MANIFEST = OUT_DIR / "keep_cut_manifest.json"

MESHES = {
    "Stone": {
        "source_node": "SM_Stone",
        "source_mesh_index": 16,
        "target_name": "SM_Stone_KeepCut",
        "target_package": "/Game/ThreePlayable/DistantScenery/KeepCut/SM_Stone_KeepCut",
        "base_material": "/Game/ThreePlayable/DistantScenery/Materials/M_AshDistantSceneryStone",
        "expected_kept_triangles": 1192,
        "expected_removed_triangles": 2200,
        "nanite": True,
    },
    "Roof": {
        "source_node": "SM_Roof",
        "source_mesh_index": 17,
        "target_name": "SM_Roof_KeepCut",
        "target_package": "/Game/ThreePlayable/DistantScenery/KeepCut/SM_Roof_KeepCut",
        "base_material": "/Game/ThreePlayable/DistantScenery/Materials/M_AshDistantSceneryRoof",
        "expected_kept_triangles": 224,
        "expected_removed_triangles": 320,
        "nanite": True,
    },
    "Apertures": {
        "source_node": "SM_Apertures",
        "source_mesh_index": 18,
        "target_name": "SM_Apertures_KeepCut",
        "target_package": "/Game/ThreePlayable/DistantScenery/KeepCut/SM_Apertures_KeepCut",
        "base_material": "/Game/ThreePlayable/DistantScenery/Materials/M_AshDistantSceneryApertures",
        "expected_kept_triangles": 189,
        "expected_removed_triangles": 324,
        "nanite": False,
    },
}

KEEP_COMPONENT_GATE = {"min_x_gltf": 80.0, "min_z_gltf": 55.0}
WELD_METERS = 1e-4
LAND_SAMPLE_GRID = 5
UE_TARGET_SIZE_CM = [4500.0, 4000.0, 4850.0]
FAR_KEEP_SIM_CAMERA = {"position": [58.0, 46.0, -18.0], "look": [120.0, 72.0, -70.0], "vfov": 55.0}
PLAYER_START_CM = [0.0, 550.0, 95.0]
PLAYER_PIVOT_HEIGHT_CM = 162.0
OVER_SHOULDER_DISTANCE_CM = 340.0
OVER_SHOULDER_SHOULDER_CM = 78.0

_COMPONENT_TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
_DIMS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def read_glb(path: Path) -> tuple[dict, bytes, bytes]:
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF" and version == 2 and total == len(raw), f"Bad GLB: {path}")
    offset = 12
    doc = None
    binary = b""
    while offset < total:
        length, chunk_type = struct.unpack_from("<II", raw, offset)
        payload = raw[offset + 8 : offset + 8 + length]
        require(offset + 8 + length <= total, f"Truncated GLB chunk: {path}")
        if chunk_type == 0x4E4F534A:
            doc = json.loads(payload.decode("utf-8").rstrip("\x00 "))
        elif chunk_type == 0x004E4942:
            binary = payload
        offset += 8 + length
    require(doc is not None and binary, f"Missing GLB chunks: {path}")
    return doc, binary, raw


def write_glb(path: Path, doc: dict, binary: bytes) -> None:
    json_payload = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    json_payload += b" " * (-len(json_payload) % 4)
    binary_payload = bytes(binary) + b"\x00" * (-len(binary) % 4)
    total = 12 + 8 + len(json_payload) + 8 + len(binary_payload)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as stream:
        stream.write(struct.pack("<4sII", b"glTF", 2, total))
        stream.write(struct.pack("<II", len(json_payload), 0x4E4F534A))
        stream.write(json_payload)
        stream.write(struct.pack("<II", len(binary_payload), 0x004E4942))
        stream.write(binary_payload)


def accessor(doc: dict, binary: bytes, index: int) -> np.ndarray:
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    dims = _DIMS[a["type"]]
    dtype = np.dtype(_COMPONENT_TYPES[a["componentType"]])
    start = int(view.get("byteOffset", 0)) + int(a.get("byteOffset", 0))
    stride = int(view.get("byteStride", dtype.itemsize * dims))
    arr = np.ndarray((a["count"], dims), dtype=dtype, buffer=binary, offset=start, strides=(stride, dtype.itemsize)).copy()
    return arr.reshape(-1) if dims == 1 else arr


def connected_components(positions: np.ndarray, triangles: np.ndarray) -> list[dict]:
    """Weld coincident positions so UV/normal seams do not split structures."""
    keys = np.round(positions / WELD_METERS).astype(np.int64)
    unique: dict[tuple[int, int, int], int] = {}
    welded = np.empty(len(keys), dtype=np.int64)
    for i, key in enumerate(map(tuple, keys)):
        if key not in unique:
            unique[key] = len(unique)
        welded[i] = unique[key]
    parent = np.arange(len(unique), dtype=np.int64)

    def find(x: int) -> int:
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return int(x)

    def union(a: int, b: int) -> None:
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra

    for tri in welded[triangles]:
        union(int(tri[0]), int(tri[1]))
        union(int(tri[0]), int(tri[2]))
    roots = np.array([find(int(v)) for v in welded], dtype=np.int64)
    roots_by_tri = roots[triangles[:, 0]]
    result = []
    for root in np.unique(roots_by_tri):
        tri = triangles[roots_by_tri == root]
        vertices = np.unique(tri)
        lo = positions[vertices].min(axis=0)
        hi = positions[vertices].max(axis=0)
        result.append({
            "triangles": tri,
            "vertices": vertices,
            "lo_gltf": [float(v) for v in lo],
            "hi_gltf": [float(v) for v in hi],
            "center_gltf": [float(v) for v in positions[vertices].mean(axis=0)],
        })
    return result


def is_old_keep(component: dict) -> bool:
    # Require the whole component to sit in the isolated high quadrant. This
    # preserves any component that bridges toward the lower pass village.
    lo = component["lo_gltf"]
    return lo[0] >= KEEP_COMPONENT_GATE["min_x_gltf"] and lo[2] >= KEEP_COMPONENT_GATE["min_z_gltf"]


def land_height_at(doc: dict, binary: bytes, x: float, z: float) -> float | None:
    best = None
    for mesh_index in range(16):
        primitive = doc["meshes"][mesh_index]["primitives"][0]
        positions = accessor(doc, binary, primitive["attributes"]["POSITION"]).astype(np.float64)
        triangles = accessor(doc, binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
        a = positions[triangles[:, 0]]
        b = positions[triangles[:, 1]]
        c = positions[triangles[:, 2]]
        v0 = b[:, [0, 2]] - a[:, [0, 2]]
        v1 = c[:, [0, 2]] - a[:, [0, 2]]
        v2 = np.array([x, z], dtype=np.float64) - a[:, [0, 2]]
        den = v0[:, 0] * v1[:, 1] - v0[:, 1] * v1[:, 0]
        valid = np.abs(den) > 1e-12
        u = np.zeros(len(den), dtype=np.float64)
        v = np.zeros(len(den), dtype=np.float64)
        u[valid] = (v2[valid, 0] * v1[valid, 1] - v2[valid, 1] * v1[valid, 0]) / den[valid]
        v[valid] = (v0[valid, 0] * v2[valid, 1] - v0[valid, 1] * v2[valid, 0]) / den[valid]
        inside = valid & (u >= -1e-7) & (v >= -1e-7) & (u + v <= 1.0 + 1e-7)
        if inside.any():
            y = a[inside, 1] + u[inside] * (b[inside, 1] - a[inside, 1]) + v[inside] * (c[inside, 1] - a[inside, 1])
            current = float(y.max())
            best = current if best is None else max(best, current)
    return best


def sim_to_ue_cm(point: list[float]) -> list[float]:
    return [100.0 * point[0], -100.0 * point[2], 100.0 * point[1]]


def look_at_rotation_deg(eye: list[float], target: list[float]) -> list[float]:
    dx, dy, dz = (target[i] - eye[i] for i in range(3))
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return [pitch, yaw, 0.0]


def approx_over_shoulder_camera(pivot_cm: list[float], rotation_deg: list[float]) -> list[float]:
    pitch = math.radians(rotation_deg[0])
    yaw = math.radians(rotation_deg[1])
    cp, sp, cy, sy = math.cos(pitch), math.sin(pitch), math.cos(yaw), math.sin(yaw)
    forward = np.array([cp * cy, cp * sy, sp], dtype=np.float64)
    right = np.array([-sy, cy, 0.0], dtype=np.float64)
    pivot = np.array(pivot_cm, dtype=np.float64)
    camera = pivot - forward * OVER_SHOULDER_DISTANCE_CM + right * OVER_SHOULDER_SHOULDER_CM
    return [float(v) for v in camera]


def main() -> None:
    require(SOURCE.is_file(), f"Missing source GLB: {SOURCE}")
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    doc, source_binary, raw = read_glb(SOURCE)
    output_doc = {
        "asset": {"version": "2.0", "generator": "AshenWatch KeepCut"},
        "scene": 0,
        "scenes": [{"name": "SceneryKeepCut", "nodes": [0, 1, 2]}],
        "nodes": [],
        "meshes": [],
        "materials": [],
        "accessors": list(doc["accessors"]),
        "bufferViews": list(doc["bufferViews"]),
        "buffers": [],
    }
    binary = bytearray(source_binary)
    mesh_records = []
    keep_aggregate = {"lo_gltf": [math.inf] * 3, "hi_gltf": [-math.inf] * 3}
    for kind, spec in MESHES.items():
        mesh_index = spec["source_mesh_index"]
        primitive = doc["meshes"][mesh_index]["primitives"][0]
        positions = accessor(doc, source_binary, primitive["attributes"]["POSITION"]).astype(np.float64)
        triangles = accessor(doc, source_binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
        components = connected_components(positions, triangles)
        removed = [c for c in components if is_old_keep(c)]
        kept = [c for c in components if not is_old_keep(c)]
        removed_triangles = sum(len(c["triangles"]) for c in removed)
        kept_triangles = sum(len(c["triangles"]) for c in kept)
        require(removed_triangles == spec["expected_removed_triangles"],
                f"{kind}: removed triangles {removed_triangles} != expected {spec['expected_removed_triangles']}")
        require(kept_triangles == spec["expected_kept_triangles"],
                f"{kind}: kept triangles {kept_triangles} != expected {spec['expected_kept_triangles']}")

        kept_indices = np.concatenate([c["triangles"] for c in kept], axis=0).reshape(-1).astype(np.uint32)
        require(len(kept_indices) % 3 == 0 and len(kept_indices) > 0, f"{kind}: empty cut mesh")
        while len(binary) % 4:
            binary.append(0)
        offset = len(binary)
        binary.extend(kept_indices.astype("<u4").tobytes())
        require(len(binary) - offset > 0, f"{kind}: empty index buffer")

        buffer_view_index = len(output_doc["bufferViews"])
        output_doc["bufferViews"].append({
            "buffer": 0,
            "byteOffset": offset,
            "byteLength": len(binary) - offset,
            "target": 34963,
        })
        accessor_index = len(output_doc["accessors"])
        output_doc["accessors"].append({
            "bufferView": buffer_view_index,
            "componentType": 5125,
            "count": int(len(kept_indices)),
            "type": "SCALAR",
            "min": [int(kept_indices.min())],
            "max": [int(kept_indices.max())],
        })
        material_index = len(output_doc["materials"])
        output_doc["materials"].append({
            "name": spec["base_material"].rsplit("/", 1)[-1],
            "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.0, "roughnessFactor": 1.0},
        })
        out_primitive = {k: v for k, v in primitive.items() if k not in ("indices", "material")}
        out_primitive["indices"] = accessor_index
        out_primitive["material"] = material_index
        output_doc["meshes"].append({"name": spec["target_name"], "primitives": [out_primitive]})
        output_doc["nodes"].append({"name": spec["target_name"], "mesh": len(output_doc["meshes"]) - 1})

        for c in removed:
            keep_aggregate["lo_gltf"] = [min(keep_aggregate["lo_gltf"][i], c["lo_gltf"][i]) for i in range(3)]
            keep_aggregate["hi_gltf"] = [max(keep_aggregate["hi_gltf"][i], c["hi_gltf"][i]) for i in range(3)]
        mesh_records.append({
            "kind": kind,
            "source_node": spec["source_node"],
            "source_mesh_index": mesh_index,
            "target_name": spec["target_name"],
            "target_package": spec["target_package"],
            "base_material": spec["base_material"],
            "nanite": spec["nanite"],
            "attributes": sorted(primitive["attributes"].keys()),
            "source_triangles": int(len(triangles)),
            "kept_triangles": int(kept_triangles),
            "removed_triangles": int(removed_triangles),
            "kept_components": len(kept),
            "removed_components": len(removed),
            "kept_bounds_gltf": {
                "min": [float(positions[np.unique(np.concatenate([c["triangles"] for c in kept], axis=0))].min(axis=0)[i]) for i in range(3)],
                "max": [float(positions[np.unique(np.concatenate([c["triangles"] for c in kept], axis=0))].max(axis=0)[i]) for i in range(3)],
            },
            "removed_bounds_gltf": {
                "min": [min(c["lo_gltf"][i] for c in removed) for i in range(3)] if removed else None,
                "max": [max(c["hi_gltf"][i] for c in removed) for i in range(3)] if removed else None,
            },
        })
        print(f"KEEP_CUT {kind}: source={len(triangles)} kept={kept_triangles} removed={removed_triangles} "
              f"components kept/removed={len(kept)}/{len(removed)}")

    output_doc["buffers"] = [{"byteLength": len(binary)}]
    write_glb(OUT_GLB, output_doc, bytes(binary))

    stone = next(r for r in mesh_records if r["kind"] == "Stone")
    lo = keep_aggregate["lo_gltf"]
    hi = keep_aggregate["hi_gltf"]
    anchor_x_m = (lo[0] + hi[0]) * 0.5
    anchor_z_m = (lo[2] + hi[2]) * 0.5
    heights = []
    for ix in range(LAND_SAMPLE_GRID):
        for iz in range(LAND_SAMPLE_GRID):
            x = lo[0] + (hi[0] - lo[0]) * (ix / (LAND_SAMPLE_GRID - 1))
            z = lo[2] + (hi[2] - lo[2]) * (iz / (LAND_SAMPLE_GRID - 1))
            height = land_height_at(doc, source_binary, x, z)
            if height is not None:
                heights.append(height)
    require(heights, "No land height samples under the old keep")
    base_m = max(heights) - 0.5
    anchor_ue = [anchor_x_m * 100.0, anchor_z_m * 100.0, base_m * 100.0]
    keep_center_ue = [
        anchor_x_m * 100.0,
        anchor_z_m * 100.0,
        (lo[1] + hi[1]) * 50.0,
    ]
    far_eye = sim_to_ue_cm(FAR_KEEP_SIM_CAMERA["position"])
    far_look = sim_to_ue_cm(FAR_KEEP_SIM_CAMERA["look"])
    far_rot = look_at_rotation_deg(far_eye, far_look)
    vfov = FAR_KEEP_SIM_CAMERA["vfov"]
    hfov = math.degrees(2.0 * math.atan(math.tan(math.radians(vfov * 0.5)) * 16.0 / 9.0))
    gameplay_target = [anchor_ue[0], anchor_ue[1], anchor_ue[2] + 2400.0]
    gameplay_pivot = [PLAYER_START_CM[0], PLAYER_START_CM[1], PLAYER_START_CM[2] + PLAYER_PIVOT_HEIGHT_CM]
    gameplay_rot = look_at_rotation_deg(gameplay_pivot, gameplay_target)
    gameplay_camera = approx_over_shoulder_camera(gameplay_pivot, gameplay_rot)

    manifest = {
        "version": 1,
        "source_glb": str(SOURCE),
        "source_sha256": hashlib.sha256(raw).hexdigest(),
        "generated_glb": str(OUT_GLB),
        "generated_glb_sha256": hashlib.sha256(OUT_GLB.read_bytes()).hexdigest(),
        "component_method": "coincident-position weld 0.0001 m + shared-index connected components",
        "keep_component_gate": KEEP_COMPONENT_GATE,
        "well_untouched": True,
        "maps_untouched": ["/Game/Maps/ThreeOriginal", "/Game/Maps/ThreePlayable", "/Game/Maps/Blockout"],
        "keep_cluster_bounds_gltf": {"min": lo, "max": hi},
        "keep_cluster_triangles": {
            "removed": sum(r["removed_triangles"] for r in mesh_records),
            "kept_total": sum(r["kept_triangles"] for r in mesh_records),
        },
        "meshes": mesh_records,
        "placement": {
            "anchor_ue_cm": anchor_ue,
            "keep_center_ue_cm": keep_center_ue,
            "target_size_cm": UE_TARGET_SIZE_CM,
            "land_height_samples_m": heights,
            "land_base_m": base_m,
            "sink_cm": 50.0,
            "ridge_keep_yaw_degrees": 0.0,
            "ridge_keep_asset": "/Game/ThreePlayable/CinematicDressing/SM_RidgeKeep.SM_RidgeKeep",
        },
        "cameras": {
            "far_keep_web_sim": FAR_KEEP_SIM_CAMERA,
            "far_keep_ue_cm": {
                "position": far_eye,
                "look": far_look,
                "rotation_deg": far_rot,
                "vertical_fov_deg": vfov,
                "horizontal_fov_deg": hfov,
            },
            "normal_gameplay_facing_keep": {
                "player_start_ue_cm": PLAYER_START_CM,
                "pivot_ue_cm": gameplay_pivot,
                "look_ue_cm": gameplay_target,
                "control_rotation_deg": gameplay_rot,
                "approx_over_shoulder_camera_ue_cm": gameplay_camera,
                "over_shoulder_distance_cm": OVER_SHOULDER_DISTANCE_CM,
                "over_shoulder_offset_cm": OVER_SHOULDER_SHOULDER_CM,
                "pivot_height_cm": PLAYER_PIVOT_HEIGHT_CM,
                "vertical_fov_deg": vfov,
                "horizontal_fov_deg": hfov,
            },
        },
    }
    final_placement_path = OUT_DIR / "ridge_keep_placement.json"
    if final_placement_path.exists():
        final_placement = json.loads(final_placement_path.read_text())
        manifest["placement"] = {
            "authority": str(final_placement_path),
            "anchor_ue_cm": final_placement["ue_anchor_cm"],
            "uniform_scale": final_placement["ue_scale"],
            "yaw_deg": final_placement["ue_yaw_deg"],
            "foundation_bottom_m": final_placement["foundation_bottom_m"],
            "foundation_triangles": final_placement["foundation_triangles"],
        }
        manifest["cameras"]["normal_gameplay_facing_keep"] = final_placement["normal_gameplay_facing_keep"]
    OUT_MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"KEEP_CUT_OK {OUT_GLB}")
    print(f"KEEP_CUT_MANIFEST {OUT_MANIFEST}")
    printed_anchor = final_placement["ue_anchor_cm"] if final_placement_path.exists() else anchor_ue
    if final_placement_path.exists():
        printed_camera = json.loads(final_placement_path.read_text())["normal_gameplay_facing_keep"]
        print(f"KEEP_ANCHOR_UE_CM {printed_anchor}")
        print(f"FAR_KEEP_CAMERA_UE_CM {far_eye} -> {far_look} rot={far_rot}")
        print(f"NORMAL_GAMEPLAY_CAMERA_UE_CM {printed_camera['approx_over_shoulder_camera_ue_cm']} rot={printed_camera['control_rotation_deg']}")
    else:
        print(f"KEEP_ANCHOR_UE_CM {printed_anchor} (provisional; run fit_ridge_keep.py)")
        print(f"FAR_KEEP_CAMERA_UE_CM {far_eye} -> {far_look} rot={far_rot}")
        print(f"NORMAL_GAMEPLAY_CAMERA_UE_CM {gameplay_camera} rot={gameplay_rot} (provisional)")


if __name__ == "__main__":
    main()
