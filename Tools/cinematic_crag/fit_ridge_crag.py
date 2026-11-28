#!/usr/bin/env python3
"""Fit RidgeCrag.glb around the already-fitted RidgeKeep transaction.

This is the reviewable offline authority.  It reads the real crag, keep and
terrain, then writes a placement JSON plus measurable silhouette/contact
checks.  It never starts Unreal and never edits a map, material or source GLB.

The key invariant is deliberately asymmetric:
  * keep-cut success depends only on the three KeepCut meshes, RidgeKeep and
    the old 84-triangle foundation;
  * the crag is an optional visual layer.  If it is absent or fails to
    register, the foundation remains visible and the keep still transitions.
"""
from __future__ import annotations

import json
import math
from pathlib import Path

import numpy as np
from scipy.ndimage import binary_closing, binary_dilation, binary_erosion, binary_fill_holes
from scipy.spatial import ConvexHull

from crag_common import (
    KEEP_PLACEMENT,
    OUT_DIR,
    SOURCE_CRAG,
    SOURCE_KEEP,
    Terrain,
    Camera,
    combine_parts,
    depth_splat,
    foundation_surface_samples,
    keep_bottom_hull_world,
    load_keep_placement,
    load_mesh_parts,
    require,
    rotate_ue_xy,
    sha256_file,
    surface_samples_from_triangles,
    ue_from_gltf_m,
    write_json,
)

OUT_PLACEMENT = OUT_DIR / "ridge_crag_placement.json"
OUT_REPORT = OUT_DIR / "ridge_crag_fit_report.json"

YAW_STEP_DEG = 5
TOP_SUPPORT_MARGIN = 1.035
# 0.35 m gives a supported seat without letting the rim boulders climb into the
# first-floor openings.  The intrusion check below enforces < 1.5 m inside the
# full keep footprint.
PLATEAU_OVERLAP_M = 0.35
# Selected after reviewing the fixed yaw contact sheet from the actual keep and
# ridge cameras.  120 deg is the smallest credible support scale and keeps the
# weathered corner toward the southwest art camera.
SELECTED_YAW_DEG = 120.0
MAX_INTRUSION_ABOVE_BASE_M = 1.50
CAMERAS = {
    "keep": Camera("keep", [5800, 1800, 4600], [14400, 9500, 6900], 54.0, 560, 315),
    "ridge": Camera("ridge", [920, -900, 563], [14400, 9500, 7300], 78.0, 560, 315),
}


def polygon_radius_at_angles(points_xz: np.ndarray, angles: np.ndarray) -> np.ndarray:
    """Ray/ConvexHull intersection radius from the origin at each angle."""
    pts = np.asarray(points_xz, dtype=np.float64)
    hull = ConvexHull(pts)
    poly = pts[hull.vertices]
    out = np.full(len(angles), np.nan, dtype=np.float64)
    for ai, angle in enumerate(angles):
        d = np.asarray([math.cos(angle), math.sin(angle)])
        best = 0.0
        for i in range(len(poly)):
            a = poly[i]
            b = poly[(i + 1) % len(poly)]
            e = b - a
            den = d[0] * (-e[1]) - d[1] * (-e[0])
            if abs(den) < 1e-12:
                continue
            rhs = a
            t = (rhs[0] * (-e[1]) - rhs[1] * (-e[0])) / den
            u = (d[0] * rhs[1] - d[1] * rhs[0]) / den
            if t >= 0.0 and -1e-9 <= u <= 1.0 + 1e-9:
                best = max(best, t)
        out[ai] = best
    require(np.isfinite(out).all() and (out > 1e-6).all(), "Bad convex support polygon")
    return out


def weighted_quantile(values: np.ndarray, weights: np.ndarray, q: float) -> float:
    order = np.argsort(values)
    v = np.asarray(values)[order]
    w = np.asarray(weights, dtype=np.float64)[order]
    c = np.cumsum(w)
    require(c[-1] > 0, "Empty weighted quantile")
    return float(np.interp(q * c[-1], c, v))


def face_data(positions: np.ndarray, triangles: np.ndarray):
    a = positions[triangles[:, 0]]
    b = positions[triangles[:, 1]]
    c = positions[triangles[:, 2]]
    cross = np.cross(b - a, c - a)
    lengths = np.linalg.norm(cross, axis=1)
    area = lengths * 0.5
    normals = cross / np.maximum(lengths[:, None], 1e-12)
    # glTF normals may be authored either way on the closed bottom.  For
    # finding the seating plateau only an upward-facing surface makes sense.
    normals[normals[:, 1] < 0.0] *= -1.0
    return a, b, c, (a + b + c) / 3.0, normals, area


def keep_support_polygon(placement: dict) -> tuple[np.ndarray, np.ndarray]:
    hull = np.asarray(placement["bottom_hull_gltf_xz_m"], dtype=np.float64)
    local = np.column_stack((hull[:, 0] * 100.0, hull[:, 1] * 100.0))
    local = rotate_ue_xy(np.column_stack((local, np.zeros(len(local)))), float(placement["yaw_deg"]))[:, :2]
    local /= 100.0
    return local


def camera_metrics(
    cam: Camera,
    crag_vertices_cm: np.ndarray,
    crag_vertices_below_cm: np.ndarray,
    keep_vertices_cm: np.ndarray,
    keep_normals: np.ndarray,
    keep_base_cm: float,
    foundation_cm: np.ndarray,
    terrain: Terrain,
) -> dict:
    crag_depth, crag_mask = depth_splat(cam, crag_vertices_cm, dilate_px=2)

    # Foundation samples: covered means crag is nearer than the old base at
    # the same pixel.  Samples buried under the authored Land mesh are not
    # visible in game and must not dilute the cover score.
    foundation_height = terrain.height_m(foundation_cm[:, 0] / 100.0, foundation_cm[:, 1] / 100.0)
    visible_foundation = np.isfinite(foundation_height) & (foundation_cm[:, 2] / 100.0 > foundation_height + 0.05)
    foundation_cm = foundation_cm[visible_foundation]
    fpx, fdepth, fvalid = cam.project_to_pixels(foundation_cm)
    fvalid = fvalid & (fdepth > 1.0)
    fpx = fpx[fvalid]
    fdepth = fdepth[fvalid]
    covered = np.zeros(len(fdepth), dtype=bool)
    if len(fdepth):
        at_depth = crag_depth[fpx[:, 1], fpx[:, 0]]
        covered = crag_mask[fpx[:, 1], fpx[:, 0]] & (at_depth < fdepth - 20.0)

    # Only camera-facing keep vertices above the base can be visually hidden by
    # the crag.  Back-side points are intentionally excluded.
    kpx, kdepth, kval = cam.project_to_pixels(keep_vertices_cm)
    to_eye = cam.eye_cm[None, :] - keep_vertices_cm
    facing = np.einsum("ij,ij->i", keep_normals, to_eye) > 0.05 * np.maximum(np.linalg.norm(to_eye, axis=1), 1.0)
    kval &= facing & (keep_vertices_cm[:, 2] > keep_base_cm + 5.0)
    kpx = kpx[kval]
    kdepth = kdepth[kval]
    kz = keep_vertices_cm[kval, 2]
    occluded = np.zeros(len(kdepth), dtype=bool)
    if len(kdepth):
        at_depth = crag_depth[kpx[:, 1], kpx[:, 0]]
        occluded = crag_mask[kpx[:, 1], kpx[:, 0]] & (at_depth < kdepth - 15.0)
    lower = kz < keep_base_cm + 600.0

    # Silhouette roughness is an aesthetic tie-breaker, computed only on crag
    # pixels that are actually below the keep base.
    _, low_mask = depth_splat(cam, crag_vertices_below_cm, dilate_px=2)
    low_mask = binary_closing(low_mask, iterations=1)
    low_mask = binary_fill_holes(low_mask)
    area = int(low_mask.sum())
    boundary = int((low_mask & ~binary_erosion(low_mask, iterations=1)).sum()) if area else 0
    complexity = boundary / math.sqrt(area) if area else 0.0

    return {
        "foundation_visible_samples": int(len(fdepth)),
        "foundation_covered_ratio": float(covered.mean()) if len(covered) else 0.0,
        "keep_face_samples": int(len(kdepth)),
        "keep_occlusion_ratio": float(occluded.mean()) if len(occluded) else 0.0,
        "keep_lower_occlusion_ratio": float(occluded[lower].mean()) if lower.any() else 0.0,
        "visible_crag_area_px": area,
        "silhouette_complexity": float(complexity),
    }


def contact_profile(crag_vertices_cm: np.ndarray, terrain: Terrain, anchor_cm: np.ndarray) -> dict:
    """Outer ground crossing along 72 rays, from the actual crag vertices."""
    rel = crag_vertices_cm[:, :2] - anchor_cm[:2]
    r = np.linalg.norm(rel, axis=1) / 100.0
    theta = (np.arctan2(rel[:, 1], rel[:, 0]) + 2.0 * math.pi) % (2.0 * math.pi)
    angle_bins = 72
    radial_step = 0.5
    max_r = 55.0
    rbin = np.clip(np.rint(r / radial_step).astype(np.int64), 0, int(max_r / radial_step))
    tbin = np.clip((theta / (2.0 * math.pi) * angle_bins).astype(np.int64), 0, angle_bins - 1)
    z = crag_vertices_cm[:, 2] / 100.0
    envelope = np.full((angle_bins, int(max_r / radial_step) + 1), -np.inf, dtype=np.float64)
    np.maximum.at(envelope, (tbin, rbin), z)

    crossings = []
    deltas = []
    for a in range(angle_bins):
        angle = (a + 0.5) / angle_bins * 2.0 * math.pi
        rr = np.arange(0.0, max_r + 1e-9, radial_step)
        xx = anchor_cm[0] / 100.0 + rr * math.cos(angle)
        yy = anchor_cm[1] / 100.0 + rr * math.sin(angle)
        terr = np.asarray(terrain.height_m(xx, yy), dtype=np.float64)
        env = envelope[a].copy()
        valid = np.isfinite(env)
        if valid.sum() < 3:
            continue
        # Fill small vertex gaps, never extrapolate beyond the last actual
        # crag sample.
        last = np.where(valid)[0].max()
        env = np.interp(np.arange(len(env)), np.where(valid)[0], env[valid])
        inside = np.arange(len(env)) <= last
        below = inside & np.isfinite(terr) & (env <= terr + 0.05)
        # Ignore the buried inner region; we want the outermost crossing.
        idx = np.where(below)[0]
        if len(idx):
            crossings.append(float(rr[idx[-1]]))
            deltas.append(float(terr[idx[-1]] - env[idx[-1]]))

    return {
        "ray_count": angle_bins,
        "outer_crossing_radius_m_min": float(np.min(crossings)) if crossings else None,
        "outer_crossing_radius_m_median": float(np.median(crossings)) if crossings else None,
        "outer_crossing_radius_m_max": float(np.max(crossings)) if crossings else None,
        "crossed_ray_ratio": float(len(crossings) / angle_bins),
        "terrain_above_crag_at_crossing_m_min": float(np.min(deltas)) if deltas else None,
    }


def intrusion_metrics(crag_world_cm: np.ndarray, placement: dict, shrink: float) -> dict:
    from scipy.spatial import Delaunay

    anchor = np.asarray(placement["ue_anchor_cm"], dtype=np.float64)
    hull = keep_bottom_hull_world(placement)
    poly = anchor[None, :2] + (hull[:, :2] - anchor[None, :2]) * shrink
    triangulation = Delaunay(poly)
    inside = triangulation.find_simplex(crag_world_cm[:, :2]) >= 0
    if not inside.any():
        return {"shrink": shrink, "samples": 0}
    z_above_base = crag_world_cm[inside, 2] / 100.0 - anchor[2] / 100.0
    # Ignore the buried side/bottom shell; the seat/rim distribution is the
    # top surface that can physically meet the castle base.
    z_top = z_above_base[z_above_base > -2.0]
    return {
        "shrink": shrink,
        "samples": int(inside.sum()),
        "top_surface_samples": int(len(z_top)),
        "top_surface_min_m": float(z_top.min()),
        "above_base_p10_m": float(np.quantile(z_top, 0.10)),
        "above_base_p50_m": float(np.quantile(z_top, 0.50)),
        "above_base_p90_m": float(np.quantile(z_top, 0.90)),
        "above_base_p99_m": float(np.quantile(z_top, 0.99)),
        "above_base_max_m": float(z_top.max()),
        "fraction_above_1_5_m": float((z_top > MAX_INTRUSION_ABOVE_BASE_M).mean()),
        "fraction_below_minus_0_5_m": float((z_top < -0.5).mean()),
    }


def prepare_geometry():
    require(SOURCE_CRAG.is_file(), f"Missing real crag GLB: {SOURCE_CRAG}")
    crag = combine_parts(load_mesh_parts(SOURCE_CRAG))
    keep = combine_parts(load_mesh_parts(SOURCE_KEEP))
    placement = load_keep_placement(KEEP_PLACEMENT)
    terrain = Terrain.from_scenery()
    return crag, keep, placement, terrain


def plateau_data(crag) -> dict:
    p, t = crag.positions, crag.triangles
    a, b, c, centroid, normals, area = face_data(p, t)
    y_max = float(p[:, 1].max())
    y_min = float(p[:, 1].min())
    height = y_max - y_min
    # The upper 3 cm of this model is the seating slab.  Include only gently
    # upward faces so the raised rim boulders do not inflate the support area.
    top_band = centroid[:, 1] >= y_max - 0.030
    seat_faces = top_band & (normals[:, 1] >= 0.70) & (area > 1e-10)
    require(seat_faces.sum() >= 100, "No credible upward seating plateau in RidgeCrag")
    seat_y = weighted_quantile(centroid[seat_faces, 1], area[seat_faces], 0.55)
    seat_vertices = np.concatenate((a[seat_faces], b[seat_faces], c[seat_faces]))
    # Keep only the actual top slab; stray side vertices can otherwise leak in.
    seat_vertices = seat_vertices[seat_vertices[:, 1] >= seat_y - 0.015]
    hull_source = seat_vertices[:, [0, 2]]
    hull = ConvexHull(hull_source)
    poly = hull_source[hull.vertices]
    center = poly.mean(axis=0)
    return {
        "y_min_m": y_min,
        "y_max_m": y_max,
        "height_m": height,
        "seat_reference_y_m": float(seat_y),
        "seat_face_count": int(seat_faces.sum()),
        "seat_triangle_area_m2": float(area[seat_faces].sum()),
        "plateau_center_gltf_xz_m": [float(center[0]), float(center[1])],
        "plateau_hull_gltf_xz_m": [[float(x), float(z)] for x, z in poly],
        "plateau_bounds_gltf_xz_m": [[float(v) for v in poly.min(axis=0)], [float(v) for v in poly.max(axis=0)]],
    }


def scale_for_yaw(
    keep_poly: np.ndarray,
    plateau_hull: np.ndarray,
    plateau_center: np.ndarray,
    yaw_deg: float,
    keep_scale: float,
) -> tuple[float, dict]:
    rel = plateau_hull - plateau_center[None, :]
    rel_ue = rotate_ue_xy(np.column_stack((rel[:, 0], rel[:, 1], np.zeros(len(rel)))), yaw_deg)[:, :2]
    angles = np.linspace(0.0, 2.0 * math.pi, 180, endpoint=False)
    cr_r = polygon_radius_at_angles(rel_ue, angles)
    keep_r = polygon_radius_at_angles(keep_poly, angles)
    ratio = keep_r / cr_r
    scale = float(ratio.max() * keep_scale * TOP_SUPPORT_MARGIN)
    return scale, {
        "max_keep_radius_m": float(keep_r.max() * keep_scale),
        "min_plateau_radius_at_yaw_m": float(cr_r.min() * scale),
        "support_ratio_max": float(ratio.max()),
        "scale": scale,
    }


def candidate_transform(crag, keep, placement: dict, plateau: dict, yaw_deg: float, scale: float) -> dict:
    anchor_cm = np.asarray(placement["ue_anchor_cm"], dtype=np.float64)
    plateau_center = np.asarray(plateau["plateau_center_gltf_xz_m"], dtype=np.float64)
    p_center_cm = np.asarray([plateau_center[0] * 100.0, plateau_center[1] * 100.0, 0.0])
    rotated_center = rotate_ue_xy(p_center_cm[None, :], yaw_deg)[0] * scale
    location = np.asarray(
        [
            anchor_cm[0] - rotated_center[0],
            anchor_cm[1] - rotated_center[1],
            anchor_cm[2] + PLATEAU_OVERLAP_M * 100.0 - plateau["seat_reference_y_m"] * 100.0 * scale,
        ],
        dtype=np.float64,
    )
    local_cm = ue_from_gltf_m(crag.positions)
    world = rotate_ue_xy(local_cm, yaw_deg) * scale + location[None, :]

    keep_local = ue_from_gltf_m(keep.positions)
    keep_rot = rotate_ue_xy(keep_local, float(placement["yaw_deg"])) * float(placement["ue_scale"])
    keep_bounds_min = np.asarray(placement["ridge_keep_local_bounds_gltf_m"]["min"], dtype=np.float64)
    keep_center = np.asarray(
        [
            (float(placement["ridge_keep_local_bounds_gltf_m"]["min"][0]) + float(placement["ridge_keep_local_bounds_gltf_m"]["max"][0])) * 50.0,
            (float(placement["ridge_keep_local_bounds_gltf_m"]["min"][2]) + float(placement["ridge_keep_local_bounds_gltf_m"]["max"][2])) * 50.0,
            0.0,
        ]
    )
    keep_center_rot = rotate_ue_xy(keep_center[None, :], float(placement["yaw_deg"]))[0] * float(placement["ue_scale"])
    keep_location = np.asarray(
        [
            anchor_cm[0] - keep_center_rot[0],
            anchor_cm[1] - keep_center_rot[1],
            anchor_cm[2] - keep_bounds_min[1] * 100.0 * float(placement["ue_scale"]),
        ],
        dtype=np.float64,
    )
    keep_world = keep_rot + keep_location[None, :]
    keep_normals = rotate_ue_xy(keep.normals * float(placement["ue_scale"]), float(placement["yaw_deg"]))
    keep_normals /= np.maximum(np.linalg.norm(keep_normals, axis=1, keepdims=True), 1e-12)

    return {
        "yaw_deg": float(yaw_deg),
        "scale": float(scale),
        "ue_component_location_cm": [float(v) for v in location],
        "crag_world_vertices_cm": world,
        "keep_world_vertices_cm": keep_world,
        "keep_world_normals": keep_normals,
        "crag_local_min_y_m": float(crag.positions[:, 1].min()),
        "crag_local_max_y_m": float(crag.positions[:, 1].max()),
        "crag_world_min_z_m": float(world[:, 2].min() / 100.0),
        "crag_world_max_z_m": float(world[:, 2].max() / 100.0),
        "keep_base_m": float(anchor_cm[2] / 100.0),
        "keep_world_min_z_m": float(keep_world[:, 2].min() / 100.0),
        "keep_world_max_z_m": float(keep_world[:, 2].max() / 100.0),
    }


def main() -> None:
    crag, keep, placement, terrain = prepare_geometry()
    plateau = plateau_data(crag)
    keep_poly = keep_support_polygon(placement)
    foundation_cm = foundation_surface_samples(placement)
    keep_base_cm = float(placement["ue_anchor_cm"][2])

    # Keep a stable subsample for silhouette tests; the 340k crag and 400k
    # keep meshes remain the source of truth for the rendered review.
    keep_stride = max(1, len(keep.positions) // 70000)

    candidates = []
    for yaw in np.arange(0.0, 360.0, YAW_STEP_DEG):
        scale, support = scale_for_yaw(
            keep_poly,
            np.asarray(plateau["plateau_hull_gltf_xz_m"]),
            np.asarray(plateau["plateau_center_gltf_xz_m"]),
            float(yaw),
            float(placement["ue_scale"]),
        )
        tr = candidate_transform(crag, keep, placement, plateau, float(yaw), scale)
        crag_world = tr["crag_world_vertices_cm"]
        crag_below = crag_world[crag_world[:, 2] <= keep_base_cm + 50.0]
        keep_world = tr["keep_world_vertices_cm"][::keep_stride]
        keep_normals = tr["keep_world_normals"][::keep_stride]
        cam_metrics = {
            name: camera_metrics(cam, crag_world, crag_below, keep_world, keep_normals, keep_base_cm, foundation_cm, terrain)
            for name, cam in CAMERAS.items()
        }
        contact = contact_profile(crag_world, terrain, np.asarray(placement["ue_anchor_cm"], dtype=np.float64))
        min_cov = min(m["foundation_covered_ratio"] for m in cam_metrics.values())
        max_occ = max(m["keep_occlusion_ratio"] for m in cam_metrics.values())
        max_lower = max(m["keep_lower_occlusion_ratio"] for m in cam_metrics.values())
        roughness = float(np.mean([m["silhouette_complexity"] for m in cam_metrics.values()]))
        overhang = max(0.0, tr["crag_world_max_z_m"] - tr["keep_base_m"] - 1.25)
        grounded = 1.0 if contact["crossed_ray_ratio"] >= 0.95 else 0.0
        score = (
            8.0 * min_cov
            - 70.0 * max_occ
            - 90.0 * max_lower
            + 0.06 * roughness
            - 20.0 * overhang
            + 0.55 * grounded
        )
        candidates.append(
            {
                "yaw_deg": float(yaw),
                "scale": float(scale),
                "score": float(score),
                "foundation_coverage_min": float(min_cov),
                "keep_occlusion_max": float(max_occ),
                "keep_lower_occlusion_max": float(max_lower),
                "silhouette_complexity_mean": roughness,
                "contact_crossed_ray_ratio": contact["crossed_ray_ratio"],
                "overhang_above_1_25m": float(overhang),
                "support": support,
                "transform": tr,
                "cameras": cam_metrics,
                "contact": contact,
            }
        )

    candidates.sort(key=lambda c: c["score"], reverse=True)
    auto_best = candidates[0]
    selected = next((c for c in candidates if abs(c["yaw_deg"] - SELECTED_YAW_DEG) < 1e-6), None)
    require(selected is not None, f"Selected yaw {SELECTED_YAW_DEG} is not in the candidate sweep")
    chosen = selected
    tr = chosen["transform"]
    intrusion_full = intrusion_metrics(tr["crag_world_vertices_cm"], placement, 1.0)
    intrusion_inner = intrusion_metrics(tr["crag_world_vertices_cm"], placement, 0.9)
    require(intrusion_full["above_base_max_m"] <= MAX_INTRUSION_ABOVE_BASE_M,
            f"Crag intrudes {intrusion_full['above_base_max_m']:.3f} m into the keep footprint")
    require(intrusion_inner["above_base_max_m"] <= MAX_INTRUSION_ABOVE_BASE_M,
            f"Crag intrudes {intrusion_inner['above_base_max_m']:.3f} m into the inner keep footprint")

    anchor = np.asarray(placement["ue_anchor_cm"], dtype=np.float64)
    terrain_anchor = float(terrain.height_m(anchor[0] / 100.0, anchor[1] / 100.0))
    ring_heights = []
    for radius in (20.0, 25.0, 30.0, 35.0, 40.0):
        ring_heights.extend(terrain.samples_on_ring((anchor[0] / 100.0, anchor[1] / 100.0), radius, 72).tolist())
    ring_heights = np.asarray(ring_heights, dtype=np.float64)
    ring_heights = ring_heights[np.isfinite(ring_heights)]

    placement_out = {
        "version": 1,
        "status": "offline-fit-review-required",
        "source_glb": str(SOURCE_CRAG),
        "source_sha256": sha256_file(SOURCE_CRAG),
        "source_triangles": int(len(crag.triangles)),
        "source_vertices": int(len(crag.positions)),
        "source_bounds_gltf_m": {
            "min": [float(v) for v in crag.positions.min(axis=0)],
            "max": [float(v) for v in crag.positions.max(axis=0)],
        },
        "source_axes": "glTF Y-up metres; UE = (x, z, y)",
        "ue_asset": "/Game/ThreePlayable/CinematicDressing/SM_RidgeCrag",
        "source_material_slots": int(len({part.material for part in load_mesh_parts(SOURCE_CRAG)})),
        "material_policy": "preserve the imported RidgeCrag PBR material; do not assign StoneMID",
        "import_policy": "standard glTF import; preserve source pivot/orientation, no recenter",
        "nanite_recommended": True,
        "ue_component_location_cm": tr["ue_component_location_cm"],
        "ue_scale": tr["scale"],
        "ue_yaw_deg": tr["yaw_deg"],
        "plateau_center_gltf_xz_m": plateau["plateau_center_gltf_xz_m"],
        "plateau_seat_reference_y_m": plateau["seat_reference_y_m"],
        "plateau_overlap_m": PLATEAU_OVERLAP_M,
        "keep_anchor_cm": [float(v) for v in anchor],
        "keep_base_m": tr["keep_base_m"],
        "crag_world_z_m": [tr["crag_world_min_z_m"], tr["crag_world_max_z_m"]],
        "terrain_anchor_m": terrain_anchor,
        "terrain_ring_min_m": float(ring_heights.min()),
        "terrain_ring_max_m": float(ring_heights.max()),
        "foundation_fallback": {
            "asset": "/Game/ThreePlayable/DistantScenery/KeepCut/SM_RidgeKeepFoundation",
            "triangles": int(placement["foundation_triangles"]),
            "visible_without_crag": True,
            "hidden_when_crag_registered": True,
        },
        "keep_transaction_protection": {
            "crag_optional": True,
            "keep_cut_requires": [
                "SM_Stone_KeepCut",
                "SM_Roof_KeepCut",
                "SM_Apertures_KeepCut",
                "SM_RidgeKeep",
                "SM_RidgeKeepFoundation",
            ],
            "missing_crag_behavior": "keep transaction continues with the safe foundation visible",
            "crag_registration_failure_behavior": "safe foundation stays visible; keep transaction continues",
        },
        "review": {
            "selected_yaw_deg": SELECTED_YAW_DEG,
            "auto_best_yaw_deg": auto_best["yaw_deg"],
            "auto_best_score": auto_best["score"],
            "selection_reason": "fixed contact-sheet review from keep/ridge cameras; smallest credible support scale with weathered corner facing southwest",
            "best_score": chosen["score"],
            "foundation_coverage_min": chosen["foundation_coverage_min"],
            "keep_occlusion_max": chosen["keep_occlusion_max"],
            "keep_lower_occlusion_max": chosen["keep_lower_occlusion_max"],
            "silhouette_complexity_mean": chosen["silhouette_complexity_mean"],
            "contact_crossed_ray_ratio": chosen["contact_crossed_ray_ratio"],
            "support": chosen["support"],
            "cameras": chosen["cameras"],
            "contact": chosen["contact"],
            "intrusion_full_footprint": intrusion_full,
            "intrusion_inner_90pct_footprint": intrusion_inner,
            "ranking": [
                {
                    "rank": i + 1,
                    "yaw_deg": c["yaw_deg"],
                    "scale": c["scale"],
                    "score": c["score"],
                    "coverage_min": c["foundation_coverage_min"],
                    "keep_occlusion_max": c["keep_occlusion_max"],
                    "lower_occlusion_max": c["keep_lower_occlusion_max"],
                    "roughness": c["silhouette_complexity_mean"],
                    "crossed_ray_ratio": c["contact_crossed_ray_ratio"],
                }
                for i, c in enumerate(candidates[:12])
            ],
        },
    }
    write_json(OUT_PLACEMENT, placement_out)
    write_json(
        OUT_REPORT,
        {
            "version": 1,
            "plateau": {k: v for k, v in plateau.items() if k != "plateau_hull_gltf_xz_m"},
            "chosen": placement_out["review"],
            "auto_best": {
                "yaw_deg": auto_best["yaw_deg"],
                "scale": auto_best["scale"],
                "score": auto_best["score"],
            },
            "top_candidates": placement_out["review"]["ranking"],
            "crag_triangles": int(len(crag.triangles)),
            "keep_triangles": int(len(keep.triangles)),
        },
    )
    print("RIDGE_CRAG_FIT_OK")
    print(json.dumps({k: placement_out[k] for k in (
        "ue_component_location_cm", "ue_scale", "ue_yaw_deg", "crag_world_z_m",
        "terrain_anchor_m", "terrain_ring_min_m", "terrain_ring_max_m")}, indent=2))
    print(json.dumps(placement_out["review"], indent=2))
    print(OUT_PLACEMENT)
    print(OUT_REPORT)


if __name__ == "__main__":
    main()
