#!/usr/bin/env python3
"""Shift the upright real crag away from the shoulder camera so its flat top is
mostly hidden behind the keep and its craggy front becomes the visible cliff.
The safe 84-tri foundation is rendered both hidden and visible for gap checks.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from render_crag_composite import (  # noqa: E402
    CRAG_GLB,
    FOUNDATION_GLB,
    KEEP_GLB,
    KEEP_PLACEMENT,
    SCENERY_GLB,
    clear_scene,
    import_glb,
    join_meshes,
    set_ue_transform,
    rotate_about_z,
    ue_to_blender,
    look_at,
    setup_lighting,
    setup_render,
)

ROOT = Path(__file__).resolve().parent / "generated/rearshift"
RENDERS = ROOT / "renders"
RENDERS.mkdir(parents=True, exist_ok=True)

# label, scale, top_drop_m, away_from_SW_m, yaw
CANDIDATES = [
    ("s44-d03-a06-y120", 44.0, 0.3, 6.0, 120.0),
    ("s48-d05-a08-y120", 48.0, 0.5, 8.0, 120.0),
    ("s52-d05-a10-y120", 52.0, 0.5, 10.0, 120.0),
    ("s56-d10-a12-y120", 56.0, 1.0, 12.0, 120.0),
    ("s48-d00-a10-y060", 48.0, 0.0, 10.0, 60.0),
    ("s48-d00-a10-y240", 48.0, 0.0, 10.0, 240.0),
    ("s48-d05-a10-y300", 48.0, 0.5, 10.0, 300.0),
    ("s44-d10-a12-y120", 44.0, 1.0, 12.0, 120.0),
]


def stone_material(name, rgba):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = 0.9
    links.new(bsdf.outputs[0], out.inputs[0])
    return mat


def main():
    keep_placement = json.loads(KEEP_PLACEMENT.read_text())
    fit = json.loads((Path(__file__).resolve().parent / "generated/ridge_crag_fit_report.json").read_text())
    plateau = fit["plateau"]
    keep_base = float(keep_placement["ue_anchor_cm"][2]) / 100.0
    anchor = [float(v) for v in keep_placement["ue_anchor_cm"]]
    center_m = plateau["plateau_center_gltf_xz_m"]
    seat_y = float(plateau["seat_reference_y_m"])
    cam_dir = (-8600.0, -7700.0)
    n = math.hypot(*cam_dir)
    cam_dir = (cam_dir[0] / n, cam_dir[1] / n)

    clear_scene()
    scenery = import_glb(SCENERY_GLB)
    for obj in scenery:
        if obj.name.startswith(("SM_Stone", "SM_Roof", "SM_Apertures")):
            obj.hide_render = True
            obj.hide_viewport = True
    join_meshes([o for o in scenery if o.name.startswith("SM_Land")], "Scenery_Land")

    keep_obj = join_meshes(import_glb(KEEP_GLB), "RidgeKeep")
    kb = keep_placement["ridge_keep_local_bounds_gltf_m"]
    kc = [(kb["min"][0] + kb["max"][0]) * 50.0, (kb["min"][2] + kb["max"][2]) * 50.0, 0.0]
    ks = float(keep_placement["ue_scale"])
    ky = float(keep_placement["ue_yaw_deg"])
    krot = rotate_about_z(kc, [0, 0, 0], ky)
    kloc = [anchor[0] - krot[0] * ks, anchor[1] - krot[1] * ks, anchor[2] - kb["min"][1] * 100.0 * ks]
    set_ue_transform(keep_obj, kloc, ks, ky)

    foundation = join_meshes(import_glb(FOUNDATION_GLB), "SafeFoundation")
    set_ue_transform(foundation, kloc, ks, ky)
    foundation.data.materials.clear()
    foundation.data.materials.append(stone_material("SafeFoundationStone", (0.11, 0.125, 0.13, 1.0)))

    crag_obj = join_meshes(import_glb(CRAG_GLB), "RidgeCrag")
    setup_lighting(anchor, ky)
    setup_render()
    scene = bpy.context.scene
    scene.render.resolution_x = 760
    scene.render.resolution_y = 428

    data = bpy.data.cameras.new("KeepStudy")
    data.sensor_fit = "HORIZONTAL"
    data.angle_x = math.radians(54.0)
    data.clip_end = 200000.0
    keep_cam = bpy.data.objects.new("KeepStudy", data)
    scene.collection.objects.link(keep_cam)
    keep_cam.location = ue_to_blender([5800, 1800, 4600])
    look_at(keep_cam, ue_to_blender([14400, 9500, 6900]))

    data = bpy.data.cameras.new("RidgeStudy")
    data.sensor_fit = "HORIZONTAL"
    data.angle_x = math.radians(78.0)
    data.clip_end = 200000.0
    ridge_cam = bpy.data.objects.new("RidgeStudy", data)
    scene.collection.objects.link(ridge_cam)
    ridge_cam.location = ue_to_blender([920, -900, 563])
    look_at(ridge_cam, ue_to_blender([14400, 9500, 7300]))

    records = []
    for label, scale, drop, away, yaw in CANDIDATES:
        target = [anchor[0] - cam_dir[0] * away * 100.0, anchor[1] - cam_dir[1] * away * 100.0, (keep_base - drop) * 100.0]
        center_rot = rotate_about_z([center_m[0] * 100.0, center_m[1] * 100.0, 0.0], [0, 0, 0], yaw)
        loc = [target[0] - center_rot[0] * scale, target[1] - center_rot[1] * scale, target[2] - seat_y * 100.0 * scale]
        set_ue_transform(crag_obj, loc, scale, yaw)
        record = {"label": label, "scale": scale, "top_drop_m": drop, "away_from_sw_m": away, "yaw_deg": yaw, "ue_component_location_cm": loc}
        records.append(record)
        for foundation_visible in (True, False):
            foundation.hide_render = not foundation_visible
            tag = "found" if foundation_visible else "nofound"
            for view, cam in (("keep", keep_cam), ("ridge", ridge_cam)):
                scene.camera = cam
                scene.render.filepath = str(RENDERS / f"{label}-{tag}-{view}.png")
                bpy.ops.render.render(write_still=True)
    (ROOT / "index.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_REARSHIFT_CANDIDATES_OK", ROOT)


if __name__ == "__main__":
    main()
