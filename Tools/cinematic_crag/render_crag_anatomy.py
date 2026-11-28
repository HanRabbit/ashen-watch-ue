#!/usr/bin/env python3
"""Blender headless anatomy sheet for the real RidgeCrag.glb.

Run:
  /Applications/Blender.app/Contents/MacOS/Blender -b \
    --python Tools/cinematic_crag/render_crag_anatomy.py
"""
from __future__ import annotations

import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

PROJECT = Path(__file__).resolve().parents[2]
SOURCE = PROJECT / "SourceArt/cinematic_dressing/RidgeCrag.glb"
OUT = Path(__file__).resolve().parent / "generated/anatomy"
OUT.mkdir(parents=True, exist_ok=True)
SIZE = 640


def clear_scene() -> None:
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for datablocks in (bpy.data.meshes, bpy.data.curves, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        for block in list(datablocks):
            if block.users == 0:
                datablocks.remove(block)


def bounds(objects: list[bpy.types.Object]) -> tuple[Vector, Vector]:
    lo = Vector((math.inf, math.inf, math.inf))
    hi = Vector((-math.inf, -math.inf, -math.inf))
    depsgraph = bpy.context.evaluated_depsgraph_get()
    for obj in objects:
        if obj.type != "MESH":
            continue
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        for vertex in mesh.vertices:
            p = evaluated.matrix_world @ vertex.co
            lo.x, lo.y, lo.z = min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)
            hi.x, hi.y, hi.z = max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z)
        evaluated.to_mesh_clear()
    return lo, hi


def look_at(camera: bpy.types.Object, target: Vector) -> None:
    camera.rotation_euler = (target - camera.location).to_track_quat("-Z", "Y").to_euler()


def add_camera(name: str, location: Vector, target: Vector, ortho_scale: float) -> bpy.types.Object:
    data = bpy.data.cameras.new(name)
    data.type = "ORTHO"
    data.ortho_scale = ortho_scale
    data.lens = 50
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = location
    look_at(obj, target)
    return obj


def add_lighting(center: Vector, radius: float) -> None:
    world = bpy.data.worlds.new("CragAnatomyWorld") if not bpy.data.worlds else bpy.data.worlds[0]
    bpy.context.scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.045, 0.052, 0.06, 1.0)
    bg.inputs["Strength"].default_value = 0.55

    def light(name: str, loc: Vector, energy: float, size: float, color: tuple[float, float, float]) -> None:
        data = bpy.data.lights.new(name, "AREA")
        data.energy = energy
        data.shape = "DISK"
        data.size = size
        data.color = color
        obj = bpy.data.objects.new(name, data)
        bpy.context.scene.collection.objects.link(obj)
        obj.location = loc
        look_at(obj, center)

    light("Key", center + Vector((-2.2, -2.8, 2.4)) * radius, 1300 * radius * radius, radius * 2.5, (1.0, 0.91, 0.80))
    light("Fill", center + Vector((2.8, -0.8, 0.9)) * radius, 700 * radius * radius, radius * 2.8, (0.68, 0.80, 1.0))
    light("Rim", center + Vector((0.8, 2.8, 1.8)) * radius, 1500 * radius * radius, radius * 2.0, (0.86, 0.92, 1.0))


def render_view(name: str, location: Vector, target: Vector, ortho_scale: float) -> Path:
    camera = add_camera("Cam_" + name, location, target, ortho_scale)
    scene = bpy.context.scene
    scene.camera = camera
    scene.render.filepath = str(OUT / f"{name}.png")
    scene.render.image_settings.file_format = "PNG"
    scene.render.resolution_x = SIZE
    scene.render.resolution_y = SIZE
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = False
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.image_settings.color_mode = "RGBA"
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera, do_unlink=True)
    return Path(scene.render.filepath)


def main() -> None:
    if not SOURCE.is_file():
        raise SystemExit(f"Missing {SOURCE}")
    clear_scene()
    bpy.ops.import_scene.gltf(filepath=str(SOURCE))
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if not meshes:
        raise SystemExit("No meshes imported")
    lo, hi = bounds(meshes)
    center = (lo + hi) * 0.5
    size = hi - lo
    radius = max(size.x, size.y, size.z) * 0.5
    print("CRAG_BOUNDS_BLENDER", list(lo), list(hi), "SIZE", list(size))
    add_lighting(center, radius)

    target = center
    dist = max(size.x, size.y, size.z) * 3.4 + 0.2
    scale = max(size.x, size.y, size.z) * 1.22
    views = {
        "front": center + Vector((0.0, -dist, 0.0)),
        "right": center + Vector((dist, 0.0, 0.0)),
        "back": center + Vector((0.0, dist, 0.0)),
        "left": center + Vector((-dist, 0.0, 0.0)),
        "top": center + Vector((0.0, 0.0, dist)),
        "bottom": center + Vector((0.0, 0.0, -dist)),
    }
    for name, location in views.items():
        render_view(name, location, target, scale)
    print("CRAG_ANATOMY_OK", OUT)


if __name__ == "__main__":
    main()
