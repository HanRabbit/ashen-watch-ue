#!/usr/bin/env python3
"""Render the fixed yaw candidate set from the actual keep camera."""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from render_crag_composite import (  # noqa: E402
    CRAG_GLB,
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

ROOT = Path(__file__).resolve().parent / "generated/candidates"
OUT = ROOT / "renders"
OUT.mkdir(parents=True, exist_ok=True)


def main():
    index = json.loads((ROOT / "index.json").read_text())
    keep_placement = json.loads(KEEP_PLACEMENT.read_text())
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
    anchor = keep_placement["ue_anchor_cm"]
    ks = float(keep_placement["ue_scale"])
    ky = float(keep_placement["ue_yaw_deg"])
    rc = rotate_about_z(kc, [0, 0, 0], ky)
    kl = [anchor[0] - rc[0] * ks, anchor[1] - rc[1] * ks, anchor[2] - kb["min"][1] * 100.0 * ks]
    set_ue_transform(keep_obj, kl, ks, ky)

    crag_obj = join_meshes(import_glb(CRAG_GLB), "RidgeCrag")
    setup_lighting(anchor, ky)
    setup_render()
    scene = bpy.context.scene
    scene.render.resolution_x = 760
    scene.render.resolution_y = 428

    data = bpy.data.cameras.new("CandidateKeep")
    data.sensor_fit = "HORIZONTAL"
    data.angle_x = math.radians(54.0)
    data.clip_end = 200000.0
    cam = bpy.data.objects.new("CandidateKeep", data)
    scene.collection.objects.link(cam)
    cam.location = ue_to_blender([5800, 1800, 4600])
    look_at(cam, ue_to_blender([14400, 9500, 6900]))
    scene.camera = cam

    for rec in index:
        yaw = int(rec["yaw_deg"])
        set_ue_transform(crag_obj, rec["location"], float(rec["scale"]), float(yaw))
        scene.render.filepath = str(OUT / f"yaw-{yaw:03d}.png")
        bpy.ops.render.render(write_still=True)
    print("CRAG_CANDIDATE_RENDERS_OK", OUT)


if __name__ == "__main__":
    main()
