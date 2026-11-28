#!/usr/bin/env python3
"""Offline Blender-only fit evidence for the hood artifacts.

Run with:
  /Applications/Blender.app/Contents/MacOS/Blender -b --python \
    Tools/cinematic_hood/render_fit_evidence.py

This script does not launch UE, build, or a commandlet. It imports the two source
GLBs, hides nothing via bones, and renders emission-texture evidence so the
texture/UV and head-scale fit can be inspected without the old tall hat/hair.
"""
from __future__ import annotations

import math
import os
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
BODY = ROOT / "Tools/cinematic_hood/generated/WatchmanHoodBody.glb"
SHELL = ROOT / "SourceArt/cinematic_dressing/WatchHoodShell.glb"
OUT = ROOT / "Tools/cinematic_hood/evidence"
OUT.mkdir(parents=True, exist_ok=True)


def find_image(material):
    if not material or not material.use_nodes:
        return None
    for node in material.node_tree.nodes:
        if node.type == "TEX_IMAGE" and node.image:
            if "diff" in node.image.name.lower() or "base" in node.image.name.lower():
                return node.image
    for node in material.node_tree.nodes:
        if node.type == "TEX_IMAGE" and node.image:
            return node.image
    return None


def emission_material(image, name):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    material.use_backface_culling = False
    nodes = material.node_tree.nodes
    nodes.clear()
    uv = nodes.new("ShaderNodeUVMap")
    uv.uv_map = "UVMap"
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.interpolation = "Linear"
    emission = nodes.new("ShaderNodeEmission")
    output = nodes.new("ShaderNodeOutputMaterial")
    links = material.node_tree.links
    links.new(uv.outputs["UV"], tex.inputs["Vector"])
    links.new(tex.outputs["Color"], emission.inputs["Color"])
    links.new(emission.outputs[0], output.inputs["Surface"])
    return material


def add_camera(target):
    camera = bpy.data.objects.new("fit_camera", bpy.data.cameras.new("fit_camera"))
    bpy.context.scene.collection.objects.link(camera)
    bpy.context.scene.camera = camera
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = 125
    return camera


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(BODY))
    body_meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    body_armatures = [o for o in bpy.context.scene.objects if o.type == "ARMATURE"]
    if not body_meshes or not body_armatures:
        raise RuntimeError("Body mask did not import as a skinned mesh")
    bpy.context.view_layer.update()
    arm = body_armatures[0]
    head_bone = arm.pose.bones.get("mixamorig:Head_06")
    if head_bone is None:
        raise RuntimeError("Body mask lost mixamorig:Head_06")
    head = arm.matrix_world @ head_bone.head
    print("HEAD_ANCHOR_BLENDER_CM", tuple(round(v, 4) for v in head))

    body = body_meshes[0]
    body_image = find_image(body.data.materials[0] if body.data.materials else None)
    if body_image is None:
        raise RuntimeError("Body mask has no embedded base image")
    body_material = emission_material(body_image, "body_mask_evidence")
    body.data.materials.clear()
    body.data.materials.append(body_material)

    # Import the shell separately so its fit transform is explicit and auditable.
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.gltf(filepath=str(SHELL))
    added = [o for o in bpy.context.scene.objects if o not in before]
    shell = next(o for o in added if o.type == "MESH")
    shell_image = find_image(shell.data.materials[0] if shell.data.materials else None)
    if shell_image is None:
        raise RuntimeError("Shell has no embedded base image")
    shell_material = emission_material(shell_image, "hood_shell_evidence")
    shell.data.materials.clear()
    shell.data.materials.append(shell_material)
    # Shell GLB is authored as UE local metres. In Blender, map UE axes
    # (X forward, Y right, Z up) to world (Y, -X, Z), then cm-scale to Hunter.
    shell.rotation_mode = "XYZ"
    shell.rotation_euler = (0.0, 0.0, -math.pi / 2.0)
    shell.scale = (100.0, 100.0, 100.0)
    shell.location = head

    bpy.context.scene.render.engine = "BLENDER_EEVEE"
    bpy.context.scene.render.resolution_x = 900
    bpy.context.scene.render.resolution_y = 900
    bpy.context.scene.render.film_transparent = False
    bpy.context.scene.view_settings.view_transform = "Standard"
    bpy.context.scene.view_settings.look = "None"

    camera = add_camera(Vector((0, -40, 295)))
    for tag, loc in (("front", (0, -450, 295)), ("side", (-450, -40, 295)), ("back", (0, 350, 295))):
        camera.location = loc
        camera.rotation_euler = (Vector((0, -40, 295)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        bpy.context.scene.render.filepath = str(OUT / f"fit_{tag}.png")
        bpy.ops.render.render(write_still=True)

    # Body-only evidence with the same camera, for topology/mask review.
    shell.hide_render = True
    camera.location = (0, -450, 295)
    camera.rotation_euler = (Vector((0, -40, 295)) - Vector((0, -450, 295))).to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.render.filepath = str(OUT / "body_mask_front.png")
    bpy.ops.render.render(write_still=True)
    print("EVIDENCE_OK", str(OUT))


if __name__ == "__main__":
    main()
