#!/usr/bin/env python3
"""Colour-separated occlusion/contact images for independent review."""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from render_crag_composite import (  # noqa: E402
    KEEP_GLB,
    KEEP_PLACEMENT,
    PLACEMENT,
    SCENERY_GLB,
    CRAG_GLB,
    FOUNDATION_GLB,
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

OUT = Path(__file__).resolve().parent / "generated/review"
OUT.mkdir(parents=True, exist_ok=True)


def simple_material(name: str, rgba, alpha: float = 1.0, emission: float = 0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = rgba
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = 0.82
    if "Alpha" in bsdf.inputs:
        bsdf.inputs["Alpha"].default_value = alpha
    if emission > 0.0:
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = rgba
            bsdf.inputs["Emission Strength"].default_value = emission
        elif "Emission" in bsdf.inputs:
            bsdf.inputs["Emission"].default_value = rgba
            bsdf.inputs["Emission Strength"].default_value = emission
    links.new(bsdf.outputs[0], out.inputs[0])
    if alpha < 1.0:
        try:
            mat.surface_render_method = "DITHERED"
        except Exception:
            pass
    return mat


def override(obj, mat):
    obj.data.materials.clear()
    obj.data.materials.append(mat)


def ortho_camera(name, eye_cm, look_cm, ortho_scale_m):
    data = bpy.data.cameras.new(name)
    data.type = "ORTHO"
    data.ortho_scale = ortho_scale_m
    data.clip_start = 0.1
    data.clip_end = 200000.0
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = ue_to_blender(eye_cm)
    look_at(obj, ue_to_blender(look_cm))
    return obj


def render(camera, filename, hide_terrain=False, terrain_obj=None):
    scene = bpy.context.scene
    if terrain_obj is not None:
        terrain_obj.hide_render = hide_terrain
    scene.camera = camera
    scene.render.filepath = str(OUT / filename)
    bpy.ops.render.render(write_still=True)


def main():
    placement = json.loads(PLACEMENT.read_text())
    keep_placement = json.loads(KEEP_PLACEMENT.read_text())
    clear_scene()

    scenery = import_glb(SCENERY_GLB)
    for obj in scenery:
        if obj.name.startswith(("SM_Stone", "SM_Roof", "SM_Apertures")):
            obj.hide_render = True
            obj.hide_viewport = True
    terrain_obj = join_meshes([o for o in scenery if o.name.startswith("SM_Land")], "Terrain_Diag")
    override(terrain_obj, simple_material("DiagTerrain", (0.05, 0.07, 0.055, 1.0)))

    keep_obj = join_meshes(import_glb(KEEP_GLB), "RidgeKeep_Diag")
    keep_bounds = keep_placement["ridge_keep_local_bounds_gltf_m"]
    keep_center = [
        (keep_bounds["min"][0] + keep_bounds["max"][0]) * 50.0,
        (keep_bounds["min"][2] + keep_bounds["max"][2]) * 50.0,
        0.0,
    ]
    anchor = keep_placement["ue_anchor_cm"]
    keep_scale = float(keep_placement["ue_scale"])
    keep_yaw = float(keep_placement["ue_yaw_deg"])
    rc = rotate_about_z(keep_center, [0, 0, 0], keep_yaw)
    keep_loc = [
        anchor[0] - rc[0] * keep_scale,
        anchor[1] - rc[1] * keep_scale,
        anchor[2] - keep_bounds["min"][1] * 100.0 * keep_scale,
    ]
    set_ue_transform(keep_obj, keep_loc, keep_scale, keep_yaw)

    crag_obj = join_meshes(import_glb(CRAG_GLB), "RidgeCrag_Diag")
    set_ue_transform(crag_obj, placement["ue_component_location_cm"], float(placement["ue_scale"]), float(placement["ue_yaw_deg"]))
    override(crag_obj, simple_material("DiagCrag", (0.02, 0.30, 0.85, 1.0), alpha=1.0, emission=0.25))

    foundation = join_meshes(import_glb(FOUNDATION_GLB), "OldFoundation_Diag")
    set_ue_transform(foundation, keep_loc, keep_scale, keep_yaw)
    override(foundation, simple_material("DiagFoundation", (1.0, 0.015, 0.32, 1.0), alpha=1.0, emission=1.2))

    setup_lighting(anchor, keep_yaw)
    setup_render()
    scene = bpy.context.scene

    # Hero and ridge: no terrain so foundation coverage/occlusion is readable.
    data = bpy.data.cameras.new("DiagKeep")
    data.sensor_fit = "HORIZONTAL"
    data.angle_x = math.radians(54.0)
    data.clip_end = 200000.0
    keep_cam = bpy.data.objects.new("DiagKeep", data)
    scene.collection.objects.link(keep_cam)
    keep_cam.location = ue_to_blender([5800, 1800, 4600])
    look_at(keep_cam, ue_to_blender([14400, 9500, 6900]))
    render(keep_cam, "diag-keep-no-terrain.png", hide_terrain=True, terrain_obj=terrain_obj)

    data = bpy.data.cameras.new("DiagRidge")
    data.sensor_fit = "HORIZONTAL"
    data.angle_x = math.radians(78.0)
    data.clip_end = 200000.0
    ridge_cam = bpy.data.objects.new("DiagRidge", data)
    scene.collection.objects.link(ridge_cam)
    ridge_cam.location = ue_to_blender([920, -900, 563])
    look_at(ridge_cam, ue_to_blender([14400, 9500, 7300]))
    render(ridge_cam, "diag-ridge-no-terrain.png", hide_terrain=True, terrain_obj=terrain_obj)

    # Top-down footprint, terrain visible for the ground intersection.
    top_cam = ortho_camera("DiagTop", [14400, 9500, 9000], [14400, 9500, 5000], 180.0)
    render(top_cam, "diag-top.png", hide_terrain=False, terrain_obj=terrain_obj)
    render(keep_cam, "diag-keep-with-terrain-foundation.png", hide_terrain=False, terrain_obj=terrain_obj)
    print("RIDGE_CRAG_DIAGNOSTIC_OK", OUT)


if __name__ == "__main__":
    main()
