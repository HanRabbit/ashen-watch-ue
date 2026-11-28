#!/usr/bin/env python3
"""Render multi-piece real-crag field studies from spec.json."""
from __future__ import annotations

import json
import math
import os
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

SPEC_PATH = Path(os.environ.get("CRAG_FIELD_SPEC", Path(__file__).resolve().parent / "generated/field/spec.json"))
ROOT = SPEC_PATH.parent
RENDERS = ROOT / "renders"
RENDERS.mkdir(parents=True, exist_ok=True)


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
    keep_base = float(keep_placement["ue_anchor_cm"][2]) / 100.0
    anchor = [float(v) for v in keep_placement["ue_anchor_cm"]]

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
    for i in range(1, 8):
        obj = base_crag.copy()
        obj.data = base_crag.data
        obj.name = f"RidgeCrag_{i}"
        bpy.context.scene.collection.objects.link(obj)
        crags.append(obj)

    setup_lighting(anchor, ky)
    setup_render()
    scene = bpy.context.scene
    res = os.environ.get("CRAG_RES", "900x506")
    scene.render.resolution_x, scene.render.resolution_y = [int(v) for v in res.lower().split("x")]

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

    for field_name, pieces in spec.items():
        for i, obj in enumerate(crags):
            if i >= len(pieces):
                obj.hide_render = True
                continue
            obj.hide_render = False
            piece = pieces[i]
            set_ue_transform(obj, piece["ue_component_location_cm"], float(piece["scale"]), float(piece["yaw_deg"]))
        foundation_modes = (False,) if os.environ.get("CRAG_NOFOUND_ONLY") == "1" else (True, False)
        for foundation_visible in foundation_modes:
            foundation.hide_render = not foundation_visible
            tag = "found" if foundation_visible else "nofound"
            for view, cam in (("keep", keep_cam), ("ridge", ridge_cam)):
                scene.camera = cam
                scene.render.filepath = str(RENDERS / f"{field_name}-{tag}-{view}.png")
                bpy.ops.render.render(write_still=True)
    print("CRAG_FIELD_RENDERS_OK", ROOT)


if __name__ == "__main__":
    main()
