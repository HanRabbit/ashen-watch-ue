"""Independent Blender validation for the exported watchman outfit.

Run:
  /Applications/Blender.app/Contents/MacOS/Blender -b \
    --python Tools/ue/validate_watchman_outfit_blender.py

This does not compile or launch Unreal. It checks mesh counts, materials, and the
glTF Y-up -> Blender Z-up basis before UE Interchange sees the same files.
"""
from __future__ import annotations

import json
import os
from pathlib import Path

import bpy

PROJECT = Path(__file__).resolve().parents[2]
ROOT = PROJECT / "SourceArt/characters/watchman_outfit"
MANIFEST = ROOT / "watchman_outfit.json"
TOLERANCE_M = 1.0e-5


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def import_bounds(path: Path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    result = bpy.ops.import_scene.gltf(filepath=str(path))
    require(result == {"FINISHED"}, f"Blender import failed: {result}")
    bpy.context.view_layer.update()

    points = []
    triangles = 0
    materials = []
    objects = []
    for obj in bpy.data.objects:
        if obj.type != "MESH":
            continue
        objects.append(obj.name)
        obj.data.calc_loop_triangles()
        triangles += len(obj.data.loop_triangles)
        for material in obj.data.materials:
            if material and material.name not in materials:
                materials.append(material.name)
        for vertex in obj.data.vertices:
            points.append(obj.matrix_world @ vertex.co)

    require(points, f"No mesh vertices imported from {path.name}")
    minimum = [min(point[i] for point in points) for i in range(3)]
    maximum = [max(point[i] for point in points) for i in range(3)]
    return {
        "min": minimum,
        "max": maximum,
        "size": [maximum[i] - minimum[i] for i in range(3)],
        "triangles": triangles,
        "materials": materials,
        "objects": objects,
    }


def main():
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    results = {}
    for key, record in manifest["assets"].items():
        path = ROOT / record["file"]
        require(path.is_file(), f"Missing exported GLB: {path}")
        actual = import_bounds(path)

        bound = record["exportedBoundsMeters"]
        # Blender imports glTF (X, Y, Z) as (X, -Z, Y).
        expected_min = [bound["min"][0], -bound["max"][2], bound["min"][1]]
        expected_max = [bound["max"][0], -bound["min"][2], bound["max"][1]]
        for axis in range(3):
            require(abs(actual["min"][axis] - expected_min[axis]) <= TOLERANCE_M,
                    f"{key}: min axis {axis} drift {actual['min'][axis]} vs {expected_min[axis]}")
            require(abs(actual["max"][axis] - expected_max[axis]) <= TOLERANCE_M,
                    f"{key}: max axis {axis} drift {actual['max'][axis]} vs {expected_max[axis]}")
        require(actual["triangles"] == int(record["triangles"]),
                f"{key}: triangles {actual['triangles']} != {record['triangles']}")
        expected_materials = {
            "cloth": "AW_WatchmanCloth",
            "leather": "AW_WatchmanLeather",
            "void": "AW_WatchmanVoid",
        }
        for slot in record["materialSlots"]:
            require(expected_materials[slot] in actual["materials"], f"{key}: missing {slot} material")
        actual["expectedBlenderBounds"] = {"min": expected_min, "max": expected_max}
        results[key] = actual
        print("WATCHMAN_OUTFIT_MESH", key, json.dumps(actual, sort_keys=True))

    report = {
        "ok": True,
        "sourceCommit": manifest["source"]["commit"],
        "sourceManifestSha256": __import__("hashlib").sha256(MANIFEST.read_bytes()).hexdigest(),
        "blenderVersion": bpy.app.version_string,
        "coordinateCheck": "glTF Y-up -> Blender Z-up: (X, -Z, Y)",
        "toleranceMeters": TOLERANCE_M,
        "assets": results,
    }
    output = ROOT / "blender_verification.json"
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("WATCHMAN_OUTFIT_BLENDER_OK", output)


if __name__ == "__main__":
    main()
