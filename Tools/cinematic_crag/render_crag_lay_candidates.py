#!/usr/bin/env python3
"""Lay the real crag on its side to expose the irregular strata as an outcrop.

The crag's authored flat top is not used as the castle seat here; it becomes a
vertical face that can be buried or turned away from the shoulder camera.  The
safe 84-tri foundation remains the structural support in every candidate.
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Euler, Vector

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

ROOT = Path(__file__).resolve().parent / "generated/lay"
RENDERS = ROOT / "renders"
RENDERS.mkdir(parents=True, exist_ok=True)

# label, pitch_deg, yaw_deg, scale, top_drop_m, offset_toward_sw_m
CANDIDATES = [
    ("p70-s22-y120-d0-o04", 70.0, 120.0, 22.0, 0.0, 4.0),
    ("p80-s24-y120-d0-o04", 80.0, 120.0, 24.0, 0.0, 4.0),
    ("p90-s26-y120-d0-o04", 90.0, 120.0, 26.0, 0.0, 4.0),
    ("p90-s30-y120-d1-o06", 90.0, 120.0, 30.0, 1.0, 6.0),
    ("p80-s30-y240-d0-o04", 80.0, 240.0, 30.0, 0.0, 4.0),
    ("p80-s30-y300-d0-o04", 80.0, 300.0, 30.0, 0.0, 4.0),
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


def local_aabb(obj):
    return [Vector(c) for c in obj.bound_box]


def transform_aabb(obj, pitch, yaw, scale):
    # Blender mirror of the UE transform used for the render.
    rot = Euler((math.radians(pitch), 0.0, -math.radians(yaw)), "XYZ").to_matrix()
    pts = [rot @ (p * scale) for p in local_aabb(obj)]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return lo, hi


def main():
    keep_placement = json.loads(KEEP_PLACEMENT.read_text())
    keep_base = float(keep_placement["ue_anchor_cm"][2]) / 100.0
    anchor = [float(v) for v in keep_placement["ue_anchor_cm"]]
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
    for label, pitch, yaw, scale, drop, offset in CANDIDATES:
        rot = Euler((math.radians(pitch), 0.0, -math.radians(yaw)), "XYZ").to_matrix()
        pts = [rot @ (Vector(c) * scale) for c in local_aabb(crag_obj)]
        lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
        hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
        center = (lo + hi) * 0.5
        target_center = [anchor[0] + cam_dir[0] * offset * 100.0, anchor[1] + cam_dir[1] * offset * 100.0]
        target_top = (keep_base - drop) * 100.0
        loc_ue = [target_center[0] - center.x * 100.0, target_center[1] + center.y * 100.0, target_top - hi.z * 100.0]
        crag_obj.rotation_mode = "XYZ"
        crag_obj.rotation_euler = (math.radians(pitch), 0.0, -math.radians(yaw))
        crag_obj.scale = (scale, scale, scale)
        crag_obj.location = Vector((loc_ue[0] / 100.0, -loc_ue[1] / 100.0, loc_ue[2] / 100.0))
        record = {"label": label, "pitch_deg": pitch, "yaw_deg": yaw, "scale": scale, "top_drop_m": drop, "offset_toward_sw_m": offset, "ue_component_location_cm": loc_ue}
        records.append(record)
        for foundation_visible in (True, False):
            foundation.hide_render = not foundation_visible
            tag = "found" if foundation_visible else "nofound"
            for view, cam in (("keep", keep_cam), ("ridge", ridge_cam)):
                scene.camera = cam
                scene.render.filepath = str(RENDERS / f"{label}-{tag}-{view}.png")
                bpy.ops.render.render(write_still=True)
    (ROOT / "index.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_LAY_CANDIDATES_OK", ROOT)


if __name__ == "__main__":
    main()
