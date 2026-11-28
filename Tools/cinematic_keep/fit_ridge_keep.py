#!/usr/bin/env python3
"""Fit actual RidgeKeep.glb to the source ridge and generate a rock foundation.

Offline only. The output foundation mesh is in RidgeKeep local metres so the
runtime can attach it with the exact same uniform scale/yaw/anchor as the keep.
"""
from __future__ import annotations

import hashlib
import json
import math
from pathlib import Path

import numpy as np
from scipy.interpolate import LinearNDInterpolator
from scipy.spatial import ConvexHull

from cut_scenery_keep import OUT_DIR, PROJECT, read_glb, write_glb, accessor

RIDGE = PROJECT / "SourceArt/cinematic_dressing/RidgeKeep.glb"
SCENERY = PROJECT / "SourceArt/three/scenery/Scenery.glb"
FOUNDATION_GLB = OUT_DIR / "RidgeKeepFoundation.glb"
PLACEMENT = OUT_DIR / "ridge_keep_placement.json"

# Local ridge search around the old keep, constrained to preserve the tower
# silhouette rather than selecting the lowest/smallest possible castle.
SEARCH_SCALES = np.arange(20.0, 22.01, 0.5)
SEARCH_X = np.arange(132.0, 148.01, 1.0)
SEARCH_Z = np.arange(88.0, 100.01, 1.0)
EDGE_SAMPLES_PER_HULL_EDGE = 16
FOUNDATION_TOP_EXPAND = 1.02
FOUNDATION_BOTTOM_EXPAND = 1.16
FOUNDATION_BOTTOM_INTO_ROCK_M = 2.0
FOUNDATION_TOP_CLEARANCE_M = 0.20
OLD_KEEP_GATE = (80.0, 55.0)  # min source x/z of old keep components
PLAYER_START_CM = [0.0, 550.0, 95.0]
PLAYER_PIVOT_HEIGHT_CM = 162.0
OVER_SHOULDER_DISTANCE_CM = 340.0
OVER_SHOULDER_OFFSET_CM = 78.0


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def bottom_hull(ridge_doc: dict, ridge_binary: bytes):
    primitive = ridge_doc["meshes"][0]["primitives"][0]
    positions = accessor(ridge_doc, ridge_binary, primitive["attributes"]["POSITION"]).astype(np.float64)
    colors = accessor(ridge_doc, ridge_binary, primitive["attributes"]["COLOR_0"]).astype(np.float64) if "COLOR_0" in primitive["attributes"] else None
    y = positions[:, 1]
    lo, hi = float(y.min()), float(y.max())
    bottom = positions[y <= lo + (hi - lo) * 0.05]
    hull = ConvexHull(bottom[:, [0, 2]])
    hull_points = bottom[hull.vertices][:, [0, 2]]
    bottom_points = bottom[:, [0, 2]]
    return positions, hull_points, bottom_points, colors, lo, hi


def sample_hull_edges(hull_points: np.ndarray, per_edge: int) -> np.ndarray:
    samples = []
    for i in range(len(hull_points)):
        a = hull_points[i]
        b = hull_points[(i + 1) % len(hull_points)]
        for t in np.linspace(0.0, 1.0, per_edge, endpoint=False):
            samples.append(a + (b - a) * t)
    return np.asarray(samples)


def land_sampler(scenery_doc: dict, scenery_binary: bytes):
    points = []
    heights = []
    for mesh_index in range(16):
        primitive = scenery_doc["meshes"][mesh_index]["primitives"][0]
        positions = accessor(scenery_doc, scenery_binary, primitive["attributes"]["POSITION"]).astype(np.float64)
        points.append(positions[:, [0, 2]])
        heights.append(positions[:, 1])
    xy = np.concatenate(points)
    height = np.concatenate(heights)
    unique: dict[tuple[float, float], float] = {}
    for i, (x, z) in enumerate(xy):
        unique[(round(float(x), 5), round(float(z), 5))] = float(height[i])
    xy = np.asarray(list(unique.keys()))
    height = np.asarray(list(unique.values()))
    return LinearNDInterpolator(xy, height, fill_value=np.nan)


def old_keep_pca(scenery_doc: dict, scenery_binary: bytes) -> float:
    primitive = scenery_doc["meshes"][16]["primitives"][0]
    positions = accessor(scenery_doc, scenery_binary, primitive["attributes"]["POSITION"]).astype(np.float64)
    selected = positions[(positions[:, 0] >= OLD_KEEP_GATE[0]) & (positions[:, 2] >= OLD_KEEP_GATE[1])]
    require(len(selected) > 16, "Not enough old keep vertices for PCA")
    xy = selected[:, [0, 2]]
    xy = xy - xy.mean(axis=0)
    _, vectors = np.linalg.eigh(np.cov(xy.T))
    major = vectors[:, np.argmax(np.linalg.eigvalsh(np.cov(xy.T)))]
    angle = math.degrees(math.atan2(major[1], major[0]))
    # Normalize the undirected major axis to [-90, 90].
    while angle > 90.0:
        angle -= 180.0
    while angle <= -90.0:
        angle += 180.0
    return angle


def ridge_pca(bottom_points: np.ndarray) -> float:
    xy = bottom_points - bottom_points.mean(axis=0)
    _, vectors = np.linalg.eigh(np.cov(xy.T))
    major = vectors[:, np.argmax(np.linalg.eigvalsh(np.cov(xy.T)))]
    angle = math.degrees(math.atan2(major[1], major[0]))
    while angle > 90.0:
        angle -= 180.0
    while angle <= -90.0:
        angle += 180.0
    return angle


def rotate_xz(points: np.ndarray, yaw_deg: float) -> np.ndarray:
    a = math.radians(yaw_deg)
    r = np.array([[math.cos(a), -math.sin(a)], [math.sin(a), math.cos(a)]])
    return points @ r.T


def choose_placement(samples: np.ndarray, hull_points: np.ndarray, ridge_height_m: float, terrain) -> dict:
    old_center = np.array([(112.3450927734375 + 155.59078979492188) * 0.5,
                           (77.95700073242188 + 115.91600036621094) * 0.5])
    candidates = []
    for scale in SEARCH_SCALES:
        for cx in SEARCH_X:
            for cz in SEARCH_Z:
                world = rotate_xz(samples * scale, RIDGE_YAW_PENDING) + np.array([cx, cz])
                heights = terrain(world[:, 0], world[:, 1])
                heights = heights[~np.isnan(heights)]
                if len(heights) < len(samples) * 0.95:
                    continue
                hmin, hmax = float(heights.min()), float(heights.max())
                base = hmax + FOUNDATION_TOP_CLEARANCE_M
                top = base + ridge_height_m * scale
                dist = float(np.linalg.norm(np.array([cx, cz]) - old_center))
                if top < 88.0 or base < 47.0 or hmax - hmin > 20.0:
                    continue
                score = (hmax - hmin) * 3.0 + abs(top - 90.0) * 0.5 + dist * 0.15
                candidates.append({
                    "score": score,
                    "scale": float(scale),
                    "center_gltf_xz": [float(cx), float(cz)],
                    "distance_from_old_center_m": dist,
                    "edge_min_m": hmin,
                    "edge_max_m": hmax,
                    "edge_range_m": hmax - hmin,
                    "keep_base_m": base,
                    "keep_top_m": top,
                })
    require(candidates, "No valid RidgeKeep placement candidates")
    candidates.sort(key=lambda item: item["score"])
    return candidates[0]


def append_foundation_geometry(hull_points: np.ndarray, color: np.ndarray, top_y: float, bottom_y: float):
    top = hull_points * FOUNDATION_TOP_EXPAND
    bottom = hull_points * FOUNDATION_BOTTOM_EXPAND
    positions = []
    normals = []
    uvs = []
    colors = []
    indices = []

    def add_triangle(a, b, c, normal):
        base = len(positions)
        for point in (a, b, c):
            positions.append([float(point[0]), float(point[1]), float(point[2])])
            normals.append([float(normal[0]), float(normal[1]), float(normal[2])])
            uvs.append([float(point[0] * 0.2 + 0.5), float(point[2] * 0.2 + 0.5)])
            colors.append([float(color[0]), float(color[1]), float(color[2])])
        indices.extend([base, base + 1, base + 2])

    # Sides.
    for i in range(len(top)):
        j = (i + 1) % len(top)
        a = np.array([top[i, 0], top_y, top[i, 1]])
        b = np.array([top[j, 0], top_y, top[j, 1]])
        c = np.array([bottom[j, 0], bottom_y, bottom[j, 1]])
        d = np.array([bottom[i, 0], bottom_y, bottom[i, 1]])
        normal = np.cross(b - a, d - a)
        length = np.linalg.norm(normal)
        require(length > 1e-9, "Degenerate foundation side")
        normal = normal / length
        center = (a + b + c + d) * 0.25
        if np.dot(normal, np.array([center[0], 0.0, center[2]])) < 0.0:
            normal = -normal
        add_triangle(a, b, c, normal)
        add_triangle(a, c, d, normal)

    # Top cap.
    top_center = np.array([0.0, top_y, 0.0])
    for i in range(len(top)):
        j = (i + 1) % len(top)
        add_triangle(top_center, np.array([top[i, 0], top_y, top[i, 1]]), np.array([top[j, 0], top_y, top[j, 1]]), np.array([0.0, 1.0, 0.0]))

    # Bottom cap.
    bottom_center = np.array([0.0, bottom_y, 0.0])
    for i in range(len(bottom)):
        j = (i + 1) % len(bottom)
        add_triangle(bottom_center, np.array([bottom[j, 0], bottom_y, bottom[j, 1]]), np.array([bottom[i, 0], bottom_y, bottom[i, 1]]), np.array([0.0, -1.0, 0.0]))
    return np.asarray(positions, dtype=np.float32), np.asarray(normals, dtype=np.float32), np.asarray(uvs, dtype=np.float32), np.asarray(colors, dtype=np.float32), np.asarray(indices, dtype=np.uint32)


def build_foundation_glb(hull_points, color, top_y, bottom_y):
    positions, normals, uvs, colors, indices = append_foundation_geometry(hull_points, color, top_y, bottom_y)
    # Append immutable attribute buffers.
    binary = bytearray()
    views = []
    accessors = []

    def append_array(array: np.ndarray, component_type: int, type_name: str, dimensions: int):
        nonlocal binary
        while len(binary) % 4:
            binary.append(0)
        offset = len(binary)
        binary.extend(array.astype(np.dtype(_COMPONENT_NP[component_type]), copy=False).tobytes())
        view_index = len(views)
        views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(binary) - offset})
        accessor_index = len(accessors)
        accessor = {
            "bufferView": view_index,
            "componentType": component_type,
            "count": int(len(array)),
            "type": type_name,
        }
        if type_name == "VEC3":
            accessor["min"] = [float(v) for v in array.min(axis=0)]
            accessor["max"] = [float(v) for v in array.max(axis=0)]
        accessors.append(accessor)
        return accessor_index

    pos_idx = append_array(positions, 5126, "VEC3", 3)
    nrm_idx = append_array(normals, 5126, "VEC3", 3)
    uv_idx = append_array(uvs, 5126, "VEC2", 2)
    col_idx = append_array(colors, 5126, "VEC3", 3)
    # Index buffer is uint32.
    while len(binary) % 4:
        binary.append(0)
    offset = len(binary)
    binary.extend(indices.astype("<u4").tobytes())
    index_view = len(views)
    views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(binary) - offset, "target": 34963})
    index_accessor = len(accessors)
    accessors.append({
        "bufferView": index_view,
        "componentType": 5125,
        "count": int(len(indices)),
        "type": "SCALAR",
        "min": [int(indices.min())],
        "max": [int(indices.max())],
    })
    doc = {
        "asset": {"version": "2.0", "generator": "AshenWatch RidgeKeep foundation fitter"},
        "scene": 0,
        "scenes": [{"name": "SM_RidgeKeepFoundation", "nodes": [0]}],
        "nodes": [{"name": "SM_RidgeKeepFoundation", "mesh": 0}],
        "meshes": [{
            "name": "SM_RidgeKeepFoundation",
            "primitives": [{
                "attributes": {"POSITION": pos_idx, "NORMAL": nrm_idx, "TEXCOORD_0": uv_idx, "COLOR_0": col_idx},
                "indices": index_accessor,
                "material": 0,
            }],
        }],
        "materials": [{"name": "M_AshDistantSceneryStone", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.0, "roughnessFactor": 1.0}}],
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{"byteLength": len(binary)}],
    }
    write_glb(FOUNDATION_GLB, doc, bytes(binary))
    return len(indices) // 3


_COMPONENT_NP = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}


# Set after ridge_pca() because the fitter derives it from actual geometry.
RIDGE_YAW_PENDING = 0.0


def main() -> None:
    global RIDGE_YAW_PENDING
    ridge_doc, ridge_binary, ridge_raw = read_glb(RIDGE)
    ridge_positions, hull_points, bottom_points, ridge_colors, ridge_min_y, ridge_max_y = bottom_hull(ridge_doc, ridge_binary)
    scenery_doc, scenery_binary, _ = read_glb(SCENERY)
    terrain = land_sampler(scenery_doc, scenery_binary)
    old_angle = old_keep_pca(scenery_doc, scenery_binary)
    new_angle = ridge_pca(bottom_points)
    RIDGE_YAW_PENDING = old_angle - new_angle
    while RIDGE_YAW_PENDING > 90.0:
        RIDGE_YAW_PENDING -= 180.0
    while RIDGE_YAW_PENDING <= -90.0:
        RIDGE_YAW_PENDING += 180.0
    edge_samples = sample_hull_edges(hull_points, EDGE_SAMPLES_PER_HULL_EDGE)
    chosen = choose_placement(edge_samples, hull_points, ridge_max_y - ridge_min_y, terrain)
    scale = chosen["scale"]
    cx, cz = chosen["center_gltf_xz"]
    world = rotate_xz(edge_samples * scale, RIDGE_YAW_PENDING) + np.array([cx, cz])
    heights = terrain(world[:, 0], world[:, 1])
    heights = heights[~np.isnan(heights)]
    require(len(heights) == len(edge_samples), "Terrain footprint sampling fell off Land")
    hmin, hmax = float(heights.min()), float(heights.max())
    base_m = hmax + FOUNDATION_TOP_CLEARANCE_M
    bottom_m = hmin - FOUNDATION_BOTTOM_INTO_ROCK_M
    skirt_local_m = (base_m - bottom_m) / scale
    old_keep_color = None
    stone_primitive = scenery_doc["meshes"][16]["primitives"][0]
    stone_positions = accessor(scenery_doc, scenery_binary, stone_primitive["attributes"]["POSITION"]).astype(np.float64)
    stone_colors = accessor(scenery_doc, scenery_binary, stone_primitive["attributes"]["COLOR_0"]).astype(np.float64)
    keep_mask = (stone_positions[:, 0] >= OLD_KEEP_GATE[0]) & (stone_positions[:, 2] >= OLD_KEEP_GATE[1])
    old_keep_color = stone_colors[keep_mask].mean(axis=0)[:3]
    foundation_top_y = float(ridge_min_y + 0.002)  # slight overlap hides the keep/foundation seam
    foundation_bottom_y = foundation_top_y - skirt_local_m
    foundation_tris = build_foundation_glb(
        hull_points,
        old_keep_color,
        top_y=foundation_top_y,
        bottom_y=foundation_bottom_y,
    )
    top_m = base_m + (ridge_max_y - ridge_min_y) * scale
    anchor_ue = [cx * 100.0, cz * 100.0, base_m * 100.0]
    gameplay_target = [anchor_ue[0], anchor_ue[1], anchor_ue[2] + 2400.0]
    gameplay_pivot = [PLAYER_START_CM[0], PLAYER_START_CM[1], PLAYER_START_CM[2] + PLAYER_PIVOT_HEIGHT_CM]
    gameplay_yaw = math.degrees(math.atan2(gameplay_target[1] - gameplay_pivot[1], gameplay_target[0] - gameplay_pivot[0]))
    gameplay_pitch = math.degrees(math.atan2(gameplay_target[2] - gameplay_pivot[2], math.hypot(gameplay_target[0] - gameplay_pivot[0], gameplay_target[1] - gameplay_pivot[1])))
    cp, sp = math.cos(math.radians(gameplay_pitch)), math.sin(math.radians(gameplay_pitch))
    cy, sy = math.cos(math.radians(gameplay_yaw)), math.sin(math.radians(gameplay_yaw))
    gameplay_camera = [
        gameplay_pivot[0] - OVER_SHOULDER_DISTANCE_CM * cp * cy - OVER_SHOULDER_OFFSET_CM * sy,
        gameplay_pivot[1] - OVER_SHOULDER_DISTANCE_CM * cp * sy + OVER_SHOULDER_OFFSET_CM * cy,
        gameplay_pivot[2] - OVER_SHOULDER_DISTANCE_CM * sp,
    ]
    foundation_world_top_m = base_m + (foundation_top_y - ridge_min_y) * scale
    foundation_world_bottom_m = foundation_world_top_m - skirt_local_m * scale
    fmin_x = float(hull_points[:, 0].min() * FOUNDATION_BOTTOM_EXPAND)
    fmax_x = float(hull_points[:, 0].max() * FOUNDATION_BOTTOM_EXPAND)
    fmin_z = float(hull_points[:, 1].min() * FOUNDATION_BOTTOM_EXPAND)
    fmax_z = float(hull_points[:, 1].max() * FOUNDATION_BOTTOM_EXPAND)
    fmin_y = foundation_bottom_y
    fmax_y = foundation_top_y
    foundation_gltf_bounds = [[fmin_x, fmin_y, fmin_z], [fmax_x, fmax_y, fmax_z]]
    foundation_ue_bounds = [[100.0 * fmin_x, 100.0 * fmin_z, 100.0 * fmin_y], [100.0 * fmax_x, 100.0 * fmax_z, 100.0 * fmax_y]]
    placement = {
        "version": 1,
        "ridge_keep_glb": str(RIDGE),
        "ridge_keep_sha256": hashlib.sha256(ridge_raw).hexdigest(),
        "ridge_keep_local_bounds_gltf_m": {"min": [float(v) for v in ridge_positions.min(axis=0)], "max": [float(v) for v in ridge_positions.max(axis=0)]},
        "bottom_hull_gltf_xz_m": [[float(x), float(z)] for x, z in hull_points],
        "old_keep_pca_angle_deg": old_angle,
        "ridge_pca_angle_deg": new_angle,
        "yaw_deg": RIDGE_YAW_PENDING,
        "scale": scale,
        "center_gltf_xz_m": [cx, cz],
        "distance_from_old_center_m": chosen["distance_from_old_center_m"],
        "edge_terrain_min_m": hmin,
        "edge_terrain_max_m": hmax,
        "edge_terrain_range_m": hmax - hmin,
        "keep_base_m": base_m,
        "keep_top_m": top_m,
        "foundation_bottom_m": foundation_world_bottom_m,
        "foundation_world_top_m": foundation_world_top_m,
        "foundation_local_top_y_m": foundation_top_y,
        "foundation_local_bottom_y_m": foundation_bottom_y,
        "foundation_local_skirt_m": skirt_local_m,
        "foundation_world_skirt_m": foundation_world_top_m - foundation_world_bottom_m,
        "foundation_glb": str(FOUNDATION_GLB),
        "foundation_glb_sha256": hashlib.sha256(FOUNDATION_GLB.read_bytes()).hexdigest(),
        "foundation_triangles": foundation_tris,
        "foundation_local_bounds_gltf_m": foundation_gltf_bounds,
        "foundation_local_bounds_ue_cm": foundation_ue_bounds,
        "foundation_top_expand": FOUNDATION_TOP_EXPAND,
        "foundation_bottom_expand": FOUNDATION_BOTTOM_EXPAND,
        "foundation_color_linear": [float(v) for v in old_keep_color],
        "ue_anchor_cm": anchor_ue,
        "ue_scale": scale,
        "ue_yaw_deg": RIDGE_YAW_PENDING,
        "normal_gameplay_facing_keep": {
            "player_start_ue_cm": PLAYER_START_CM,
            "pivot_ue_cm": gameplay_pivot,
            "look_ue_cm": gameplay_target,
            "control_rotation_deg": [gameplay_pitch, gameplay_yaw, 0.0],
            "approx_over_shoulder_camera_ue_cm": gameplay_camera,
        },
    }
    PLACEMENT.write_text(json.dumps(placement, indent=2) + "\n", encoding="utf-8")
    print("RIDGE_KEEP_FIT_OK", json.dumps({k: placement[k] for k in (
        "yaw_deg", "scale", "center_gltf_xz_m", "edge_terrain_min_m", "edge_terrain_max_m",
        "edge_terrain_range_m", "keep_base_m", "keep_top_m", "foundation_bottom_m",
        "foundation_triangles", "ue_anchor_cm")}, indent=2))
    print("RIDGE_KEEP_FOUNDATION", FOUNDATION_GLB)
    print("RIDGE_KEEP_PLACEMENT", PLACEMENT)


if __name__ == "__main__":
    main()
