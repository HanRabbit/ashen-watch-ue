#!/usr/bin/env python3
"""Offline ring study: several partially buried real crag outcrops around the
safe foundation.  This tests whether a lower jagged collar can avoid the
single-slab/table silhouette while still covering the old 84-tri footing.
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

ROOT = Path(__file__).resolve().parent / "generated/ring"
RENDERS = ROOT / "renders"
RENDERS.mkdir(parents=True, exist_ok=True)

# Each item: (angle_deg, radius_m, scale, top_drop_m, yaw_deg)
CANDIDATES = {
    "r3-a": [
        (190.0, 12.0, 32.0, 0.6, 120.0),
        (245.0, 12.0, 30.0, 1.0, 240.0),
        (300.0, 12.0, 28.0, 1.8, 300.0),
    ],
    "r3-b": [
        (180.0, 10.0, 34.0, 0.3, 120.0),
        (240.0, 10.0, 32.0, 0.8, 180.0),
        (300.0, 10.0, 30.0, 1.5, 300.0),
    ],
    "r4-a": [
        (180.0, 12.0, 30.0, 0.6, 120.0),
        (225.0, 12.0, 28.0, 1.2, 180.0),
        (270.0, 12.0, 30.0, 1.2, 240.0),
        (315.0, 12.0, 26.0, 2.0, 300.0),
    ],
    "r4-b": [
        (195.0, 10.0, 34.0, 0.3, 120.0),
        (240.0, 10.0, 32.0, 0.8, 180.0),
        (285.0, 10.0, 34.0, 1.0, 240.0),
        (330.0, 10.0, 30.0, 1.7, 300.0),
    ],
}


def stone_material(name: str, rgba):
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

    base_crag = join_meshes(import_glb(CRAG_GLB), "RidgeCrag_0")
    crags = [base_crag]
    for i in range(1, 4):
        obj = base_crag.copy()
        obj.data = base_crag.data
        obj.name = f"RidgeCrag_{i}"
        bpy.context.scene.collection.objects.link(obj)
        crags.append(obj)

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
    for set_name, specs in CANDIDATES.items():
        for i, obj in enumerate(crags):
            if i >= len(specs):
                obj.hide_render = True
                continue
            obj.hide_render = False
            angle, radius, scale, drop, yaw = specs[i]
            a = math.radians(angle)
            target = [anchor[0] + radius * 100.0 * math.cos(a), anchor[1] + radius * 100.0 * math.sin(a), (keep_base - drop) * 100.0]
            center_rot = rotate_about_z([center_m[0] * 100.0, center_m[1] * 100.0, 0.0], [0, 0, 0], yaw)
            loc = [target[0] - center_rot[0] * scale, target[1] - center_rot[1] * scale, target[2] - seat_y * 100.0 * scale]
            rec = {"index": i, "angle_deg": angle, "radius_m": radius, "scale": scale, "top_drop_m": drop, "yaw_deg": yaw, "ue_component_location_cm": loc}
            records.append({"set": set_name, **rec})
            set_ue_transform(obj, loc, scale, yaw)
        for foundation_visible in (True, False):
            foundation.hide_render = not foundation_visible
            tag = "found" if foundation_visible else "nofound"
            for view, cam in (("keep", keep_cam), ("ridge", ridge_cam)):
                scene.camera = cam
                scene.render.filepath = str(RENDERS / f"{set_name}-{tag}-{view}.png")
                bpy.ops.render.render(write_still=True)
    (ROOT / "index.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_RING_CANDIDATES_OK", ROOT)


if __name__ == "__main__":
    main()
