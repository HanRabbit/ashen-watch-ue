#!/usr/bin/env python3
"""Render the real RidgeKeep/RidgeCrag/Scenery composite with UE art cameras.

Offline Blender only.  The placement comes from fit_ridge_crag.py; this script
does not create or modify any UE asset.
"""
from __future__ import annotations

import json
import math
import os
from pathlib import Path

import bpy
from mathutils import Vector

PROJECT = Path(__file__).resolve().parents[2]
PLACEMENT = Path(os.environ.get("CRAG_PLACEMENT", Path(__file__).resolve().parent / "generated/ridge_crag_placement.json"))
KEEP_PLACEMENT = PROJECT / "Tools/cinematic_keep/generated/ridge_keep_placement.json"
OUT = Path(__file__).resolve().parent / "generated/review"
KEEP_GLB = PROJECT / "SourceArt/cinematic_dressing/RidgeKeep.glb"
CRAG_GLB = PROJECT / "SourceArt/cinematic_dressing/RidgeCrag.glb"
SCENERY_GLB = PROJECT / "SourceArt/three/scenery/Scenery.glb"
FOUNDATION_GLB = PROJECT / "Tools/cinematic_keep/generated/RidgeKeepFoundation.glb"
OUT.mkdir(parents=True, exist_ok=True)


def clear_scene() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for blocks in (bpy.data.meshes, bpy.data.curves, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        for block in list(blocks):
            if block.users == 0:
                blocks.remove(block)


def import_glb(path: Path) -> list[bpy.types.Object]:
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=str(path))
    return [o for o in bpy.context.scene.objects if o not in before and o.type == "MESH"]


def join_meshes(objects: list[bpy.types.Object], name: str) -> bpy.types.Object:
    if not objects:
        raise RuntimeError(f"No meshes to join for {name}")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    if len(objects) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    obj.data.name = name
    return obj


def set_ue_transform(obj: bpy.types.Object, location_cm, scale: float, yaw_deg: float) -> None:
    obj.location = Vector((location_cm[0] / 100.0, -location_cm[1] / 100.0, location_cm[2] / 100.0))
    obj.rotation_euler = (0.0, 0.0, -math.radians(yaw_deg))
    obj.scale = (scale, scale, scale)


def look_at(obj: bpy.types.Object, target: Vector) -> None:
    obj.rotation_euler = (target - obj.location).to_track_quat("-Z", "Y").to_euler()


def ue_to_blender(point_cm) -> Vector:
    return Vector((point_cm[0] / 100.0, -point_cm[1] / 100.0, point_cm[2] / 100.0))


def add_camera(name: str, eye_cm, look_cm, hfov_deg: float) -> bpy.types.Object:
    data = bpy.data.cameras.new(name)
    data.sensor_fit = "HORIZONTAL"
    data.angle_x = math.radians(hfov_deg)
    data.clip_start = 0.1
    data.clip_end = 200000.0
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = ue_to_blender(eye_cm)
    look_at(obj, ue_to_blender(look_cm))
    return obj


def setup_lighting(anchor_cm, yaw_deg: float) -> None:
    scene = bpy.context.scene
    world = bpy.data.worlds.new("CragReviewWorld")
    scene.world = world
    world.use_nodes = True
    bg = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    bg.inputs["Color"].default_value = (0.34, 0.38, 0.43, 1.0)
    bg.inputs["Strength"].default_value = 0.55

    anchor = ue_to_blender(anchor_cm)
    # Light roughly from the southwest art camera, with cool overcast fill.
    key_pos = anchor + Vector((-260.0, 210.0, 210.0))
    key_data = bpy.data.lights.new("CragReviewKey", "AREA")
    key_data.energy = 900000.0
    key_data.shape = "DISK"
    key_data.size = 180.0
    key_data.color = (1.0, 0.87, 0.73)
    key = bpy.data.objects.new("CragReviewKey", key_data)
    scene.collection.objects.link(key)
    key.location = key_pos
    look_at(key, anchor)

    fill_data = bpy.data.lights.new("CragReviewFill", "AREA")
    fill_data.energy = 350000.0
    fill_data.shape = "DISK"
    fill_data.size = 260.0
    fill_data.color = (0.70, 0.82, 1.0)
    fill = bpy.data.objects.new("CragReviewFill", fill_data)
    scene.collection.objects.link(fill)
    fill.location = anchor + Vector((280.0, -250.0, 80.0))
    look_at(fill, anchor)

    sun_data = bpy.data.lights.new("CragReviewSun", "SUN")
    sun_data.energy = 0.55
    sun_data.angle = math.radians(18.0)
    sun_data.color = (0.72, 0.79, 0.90)
    sun = bpy.data.objects.new("CragReviewSun", sun_data)
    scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(48.0), 0.0, math.radians(-35.0))


def setup_render() -> None:
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 1100
    scene.render.resolution_y = 620
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.use_file_extension = True
    scene.render.film_transparent = False
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.view_settings.exposure = 0.25


def make_foundation_ghost(foundation_obj: bpy.types.Object) -> bpy.types.Material:
    mat = bpy.data.materials.new("FoundationGhost")
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    emission = nodes.new("ShaderNodeEmission" if hasattr(bpy.types, "ShaderNodeEmission") else "ShaderNodeBsdfEmission")
    emission.inputs["Color"].default_value = (1.0, 0.04, 0.42, 1.0)
    emission.inputs["Strength"].default_value = 2.4
    transparent = nodes.new("ShaderNodeBsdfTransparent")
    mix = nodes.new("ShaderNodeMixShader")
    mix.inputs[0].default_value = 0.75
    links.new(transparent.outputs[0], mix.inputs[1])
    links.new(emission.outputs[0], mix.inputs[2])
    links.new(mix.outputs[0], out.inputs[0])
    foundation_obj.data.materials.clear()
    foundation_obj.data.materials.append(mat)
    try:
        mat.surface_render_method = "DITHERED"
    except Exception:
        pass
    return mat


def render(camera: bpy.types.Object, filename: str) -> Path:
    scene = bpy.context.scene
    scene.camera = camera
    scene.render.filepath = str(OUT / filename)
    bpy.ops.render.render(write_still=True)
    return Path(scene.render.filepath)


def rotate_about_z(point_cm, pivot_cm, angle_deg):
    ax = math.radians(angle_deg)
    c, s = math.cos(ax), math.sin(ax)
    dx, dy = point_cm[0] - pivot_cm[0], point_cm[1] - pivot_cm[1]
    return [pivot_cm[0] + c * dx - s * dy, pivot_cm[1] + s * dx + c * dy, point_cm[2]]


def main() -> None:
    placement = json.loads(PLACEMENT.read_text())
    keep_placement = json.loads(KEEP_PLACEMENT.read_text())
    clear_scene()

    scenery = import_glb(SCENERY_GLB)
    for obj in scenery:
        # The high keep is replaced by the authored transaction layers.  The
        # Land tiles and every other original scenery mesh remain untouched.
        if obj.name.startswith(("SM_Stone", "SM_Roof", "SM_Apertures")):
            obj.hide_render = True
            obj.hide_viewport = True
    land = [o for o in scenery if o.name.startswith("SM_Land")]
    join_meshes(land, "Scenery_Land_Review")

    keep_obj = join_meshes(import_glb(KEEP_GLB), "RidgeKeep_Review")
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

    crag_obj = join_meshes(import_glb(CRAG_GLB), "RidgeCrag_Review")
    set_ue_transform(
        crag_obj,
        placement["ue_component_location_cm"],
        float(placement["ue_scale"]),
        float(placement["ue_yaw_deg"]),
    )

    foundation = join_meshes(import_glb(FOUNDATION_GLB), "OldFoundation_Ghost")
    set_ue_transform(foundation, keep_loc, keep_scale, keep_yaw)
    make_foundation_ghost(foundation)
    foundation.hide_render = True

    setup_lighting(anchor, keep_yaw)
    setup_render()

    cameras = {
        "keep": add_camera("Review_Keep", [5800, 1800, 4600], [14400, 9500, 6900], 54.0),
        "ridge": add_camera("Review_Ridge", [920, -900, 563], [14400, 9500, 7300], 78.0),
    }
    side_eye = rotate_about_z([5800, 1800, 4600], anchor, 90.0)
    cameras["side"] = add_camera("Review_Side", side_eye, [14400, 9500, 6900], 54.0)

    for name, camera in cameras.items():
        foundation.hide_render = True
        crag_obj.hide_render = False
        render(camera, f"{name}-clean.png")
        crag_obj.hide_render = True
        foundation.hide_render = False
        render(camera, f"{name}-foundation.png")
        crag_obj.hide_render = False
    print("RIDGE_CRAG_COMPOSITE_OK", OUT)


if __name__ == "__main__":
    main()
