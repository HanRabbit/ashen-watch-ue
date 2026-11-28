#!/usr/bin/env python3
"""Tilt each outcrop's top away from the keep so the authored mesa reads as
inclined strata instead of a horizontal table.  Offline Blender study only.
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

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

SPEC_PATH = Path(os.environ.get("CRAG_FIELD_SPEC", Path(__file__).resolve().parent / "generated/buttress/spec-slope.json"))
ROOT = SPEC_PATH.parent
RENDERS = ROOT / "tilt-renders"
RENDERS.mkdir(parents=True, exist_ok=True)
TILTS = {
    "slope-a": [8.0, 10.0, 12.0, 14.0],
    "slope-b": [10.0, 12.0, 14.0, 16.0, 18.0],
    "buttress-e": [8.0, 10.0, 12.0, 14.0, 4.0, 4.0, 4.0],
    "buttress-f": [8.0, 10.0, 12.0, 14.0, 4.0, 4.0, 4.0],
}
# optional offset so the raised inner edge does not climb the keep
TILT_Z_OFFSET_M = -0.8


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
    spec = json.loads(SPEC_PATH.read_text())
    keep_placement = json.loads(KEEP_PLACEMENT.read_text())
    fit = json.loads((Path(__file__).resolve().parent / "generated/ridge_crag_fit_report.json").read_text())
    plateau = fit["plateau"]
    center = Vector((plateau["plateau_center_gltf_xz_m"][0] * 100.0, plateau["plateau_center_gltf_xz_m"][1] * 100.0, plateau["seat_reference_y_m"] * 100.0))
    anchor = Vector([float(v) for v in keep_placement["ue_anchor_cm"]])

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
    foundation.hide_render = True

    base_crag = join_meshes(import_glb(CRAG_GLB), "RidgeCrag_0")
    crags = [base_crag]
    for i in range(1, 7):
        obj = base_crag.copy(); obj.data = base_crag.data; obj.name = f"RidgeCrag_{i}"
        bpy.context.scene.collection.objects.link(obj); crags.append(obj)

    setup_lighting(anchor, ky)
    setup_render()
    scene = bpy.context.scene
    res = os.environ.get("CRAG_RES", "640x360")
    scene.render.resolution_x, scene.render.resolution_y = [int(v) for v in res.lower().split("x")]

    data = bpy.data.cameras.new("KeepStudy"); data.sensor_fit = "HORIZONTAL"; data.angle_x = math.radians(54.0); data.clip_end = 200000.0
    keep_cam = bpy.data.objects.new("KeepStudy", data); scene.collection.objects.link(keep_cam)
    keep_cam.location = ue_to_blender([5800, 1800, 4600]); look_at(keep_cam, ue_to_blender([14400, 9500, 6900]))
    data = bpy.data.cameras.new("RidgeStudy"); data.sensor_fit = "HORIZONTAL"; data.angle_x = math.radians(78.0); data.clip_end = 200000.0
    ridge_cam = bpy.data.objects.new("RidgeStudy", data); scene.collection.objects.link(ridge_cam)
    ridge_cam.location = ue_to_blender([920, -900, 563]); look_at(ridge_cam, ue_to_blender([14400, 9500, 7300]))

    mirror = Matrix.Diagonal(Vector((1.0, -1.0, 1.0, 1.0)))
    records = []
    for field_name, pieces in spec.items():
        tilts = TILTS[field_name]
        for i, obj in enumerate(crags):
            if i >= len(pieces):
                obj.hide_render = True
                continue
            obj.hide_render = False
            piece = pieces[i]
            angle = math.radians(piece["angle_deg"])
            tilt = math.radians(tilts[i])
            tangent = Vector((-math.sin(angle), math.cos(angle), 0.0))
            r_ue = Matrix.Rotation(tilt, 4, tangent) @ Matrix.Rotation(math.radians(piece["yaw_deg"]), 4, "Z")
            scale = float(piece["scale"])
            center_rot = r_ue @ (center * scale)
            radial = Vector((math.cos(angle), math.sin(angle), 0.0))
            target_top = float(piece["target_plateau_top_m"]) + TILT_Z_OFFSET_M
            target = Vector((anchor.x + radial.x * piece["radius_m"] * 100.0, anchor.y + radial.y * piece["radius_m"] * 100.0, target_top * 100.0))
            loc_ue = target - center_rot
            b_rot = mirror @ r_ue @ mirror
            obj.rotation_mode = "XYZ"
            obj.rotation_euler = b_rot.to_euler("XYZ")
            obj.scale = (scale, scale, scale)
            obj.location = ue_to_blender(loc_ue)
            records.append({"field": field_name, "index": i, "tilt_deg": tilts[i], "ue_location_cm": list(loc_ue),
                            "blender_euler_deg": [math.degrees(v) for v in obj.rotation_euler]})
        for view, cam in (("keep", keep_cam), ("ridge", ridge_cam)):
            scene.camera = cam
            scene.render.filepath = str(RENDERS / f"{field_name}-{view}.png")
            bpy.ops.render.render(write_still=True)
    (ROOT / "tilt-index.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_TILT_RENDERS_OK", ROOT)


if __name__ == "__main__":
    main()
