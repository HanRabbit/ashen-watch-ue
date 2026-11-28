#!/usr/bin/env python3
"""Build the offline, texture-preserving WatchHoodShell.glb.

Source: SourceArt/cinematic_dressing/WatchHood.glb (Hyper3D, glTF +Z forward).
Output: SourceArt/cinematic_dressing/WatchHoodShell.glb.

The only geometric edit is removal of the generated front head/face surface:
  - an ellipsoid in source coordinates removes the generated face and eyes;
  - a lower cowl crop removes the shoulder/bust extension so this remains a
    head-scale hood shell rather than a second torso garment.
No UV, texture, material, or surviving normal is regenerated.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import math
from pathlib import Path

from glb_common import accessor_view, append_accessor, append_buffer_view, image_bytes, read_glb, write_glb

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SOURCE = ROOT / "SourceArt/cinematic_dressing/WatchHood.glb"
DEFAULT_OUTPUT = ROOT / "SourceArt/cinematic_dressing/WatchHoodShell.glb"
REPORT = Path(__file__).with_name("build_report.json")

# Source-coordinate fit. Source axes are X right, Y up, Z forward.
# The output glTF is rewritten so a normal UE glTF import yields:
#   UE +X forward, +Y right, +Z up, metres.
FIT = {
    "source_to_ue_scale": {
        "forward_source_z": 0.30,
        "right_source_x": 0.38,
        "up_source_y": 0.24,
    },
    "ue_translation_m": {"x_forward": 0.10, "y_right": -0.02, "z_up": 0.11},
    "crop_source_y_max": -0.60,
}
# Ellipsoid fitted to the generated face cavity in the source asset. It is
# expressed in source coordinates and tested against triangle centroids.
FACE_ELLIPSOID = {"center": [-0.04, 0.03, 0.40], "radii": [0.40, 0.50, 0.44]}


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def normalize(v):
    length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if length <= 1e-12:
        return (0.0, 0.0, 0.0)
    return (v[0] / length, v[1] / length, v[2] / length)


def source_to_output_position(p):
    z, y, x = p[2], p[1], p[0]
    sx = FIT["source_to_ue_scale"]
    t = FIT["ue_translation_m"]
    ue = (
        z * sx["forward_source_z"] + t["x_forward"],
        x * sx["right_source_x"] + t["y_right"],
        y * sx["up_source_y"] + t["z_up"],
    )
    # glTF -> Blender/UE import: Blender X=glTF X, Blender Y=-glTF Z,
    # Blender Z=glTF Y. The exporter convention used by the existing outfit
    # is therefore glTF (X, Y, Z) = (UE X, UE Z, -UE Y).
    return (ue[0], ue[2], -ue[1])


def source_to_output_normal(n):
    sx = FIT["source_to_ue_scale"]
    # Inverse-transpose for the anisotropic source-axis fit, then the same
    # handedness-preserving axis permutation used for positions.
    v = (n[2] / sx["forward_source_z"], n[1] / sx["up_source_y"], -n[0] / sx["right_source_x"])
    return normalize(v)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    source_bytes = args.source.read_bytes()
    doc, binary = read_glb(args.source)
    primitive = doc["meshes"][0]["primitives"][0]
    if primitive.get("mode", 4) != 4:
        raise RuntimeError("WatchHood source is not TRIANGLES")
    attrs = primitive["attributes"]
    if not all(k in attrs for k in ("POSITION", "NORMAL", "TEXCOORD_0")):
        raise RuntimeError("WatchHood source lacks POSITION/NORMAL/TEXCOORD_0")
    if attrs.get("TANGENT") is not None:
        raise RuntimeError("This source unexpectedly has tangents; extend the builder explicitly")
    positions, _ = accessor_view(doc, binary, attrs["POSITION"])
    normals, _ = accessor_view(doc, binary, attrs["NORMAL"])
    uvs, _ = accessor_view(doc, binary, attrs["TEXCOORD_0"])
    indices, _ = accessor_view(doc, binary, primitive["indices"])
    triangles = [(int(indices[i]), int(indices[i + 1]), int(indices[i + 2])) for i in range(0, len(indices), 3)]
    if len(positions) != len(normals) or len(positions) != len(uvs):
        raise RuntimeError("Source attribute counts do not match")

    cx, cy, cz = FACE_ELLIPSOID["center"]
    rx, ry, rz = FACE_ELLIPSOID["radii"]
    kept = []
    removed_face = 0
    removed_crop = 0
    for tri in triangles:
        p0, p1, p2 = positions[tri[0]], positions[tri[1]], positions[tri[2]]
        c = ((p0[0] + p1[0] + p2[0]) / 3.0,
             (p0[1] + p1[1] + p2[1]) / 3.0,
             (p0[2] + p1[2] + p2[2]) / 3.0)
        face = ((c[0] - cx) / rx) ** 2 + ((c[1] - cy) / ry) ** 2 + ((c[2] - cz) / rz) ** 2 < 1.0
        crop = c[1] < FIT["crop_source_y_max"]
        if face:
            removed_face += 1
        elif crop:
            removed_crop += 1
        else:
            kept.append(tri)
    if not kept:
        raise RuntimeError("Face removal/crop removed the entire hood")

    used = []
    remap = {}
    for tri in kept:
        for vertex_index in tri:
            if vertex_index not in remap:
                remap[vertex_index] = len(used)
                used.append(vertex_index)
    output_positions = [source_to_output_position(positions[i]) for i in used]
    output_normals = [source_to_output_normal(normals[i]) for i in used]
    output_uvs = [(float(uvs[i][0]), float(uvs[i][1])) for i in used]
    output_indices = [remap[v] for tri in kept for v in tri]

    # Start a compact JSON document but copy the source material/textures/images.
    out = {
        "asset": copy.deepcopy(doc.get("asset", {})),
        "scene": 0,
        "scenes": [{"name": "WatchHoodShellScene", "nodes": [0]}],
        "nodes": [{"name": "SM_WatchHoodShell", "mesh": 0}],
        "meshes": [{
            "name": "SM_WatchHoodShell",
            "primitives": [{
                "attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2},
                "indices": 3,
                "material": 0,
                "mode": 4,
            }],
        }],
        "materials": copy.deepcopy(doc["materials"]),
        "textures": copy.deepcopy(doc["textures"]),
        "images": copy.deepcopy(doc["images"]),
        "samplers": copy.deepcopy(doc.get("samplers", [])),
        "accessors": [],
        "bufferViews": [],
        "buffers": [{"byteLength": 0}],
    }
    out["asset"]["generator"] = "ashen-watch cinematic_hood/build_watch_hood_shell.py"
    out["asset"]["extras"] = {
        "source": args.source.name,
        "sourceSha256": sha256_bytes(source_bytes),
        "orientation": "source glTF +Z forward/+Y up -> UE +X forward/+Y right/+Z up",
        "faceEllipsoid": FACE_ELLIPSOID,
        "cropSourceYMax": FIT["crop_source_y_max"],
    }
    out["meshes"][0]["extras"] = out["asset"]["extras"]

    # New mesh buffers first; embedded image bytes follow in the same order.
    binary_out = bytearray()
    append_accessor(out, binary_out, output_positions, 5126, "VEC3", target=34962,
                    min_value=[min(p[i] for p in output_positions) for i in range(3)],
                    max_value=[max(p[i] for p in output_positions) for i in range(3)])
    append_accessor(out, binary_out, output_normals, 5126, "VEC3", target=34962)
    append_accessor(out, binary_out, output_uvs, 5126, "VEC2", target=34962)
    append_accessor(out, binary_out, output_indices, 5125, "SCALAR", target=34963)

    image_hashes = []
    for image in out["images"]:
        if "bufferView" not in image:
            raise RuntimeError("External image is not allowed; source must be self-contained")
        old_index = image["bufferView"]
        raw_image = image_bytes(doc, binary, image_index=out["images"].index(image))
        image_hashes.append(sha256_bytes(raw_image))
        view_index = append_buffer_view(out, binary_out, raw_image)
        image["bufferView"] = view_index

    out["buffers"][0]["byteLength"] = len(binary_out)
    out["accessors"][0]["min"] = [min(p[i] for p in output_positions) for i in range(3)]
    out["accessors"][0]["max"] = [max(p[i] for p in output_positions) for i in range(3)]
    write_glb(args.output, out, bytes(binary_out))

    output_bytes = args.output.read_bytes()
    out_min = [min(p[i] for p in output_positions) for i in range(3)]
    out_max = [max(p[i] for p in output_positions) for i in range(3)]
    ue_min = [out_min[0], -out_max[2], out_min[1]]
    ue_max = [out_max[0], -out_min[2], out_max[1]]
    report = {
        "schema": 1,
        "source": {"path": str(args.source.relative_to(ROOT)), "bytes": len(source_bytes), "sha256": sha256_bytes(source_bytes),
                   "vertices": len(positions), "triangles": len(triangles)},
        "output": {"path": str(args.output.relative_to(ROOT)), "bytes": len(output_bytes), "sha256": sha256_bytes(output_bytes),
                   "vertices": len(used), "triangles": len(kept),
                   "boundsGlbMeters": {"min": out_min, "max": out_max},
                   "boundsUeImportedMeters": {"min": ue_min, "max": ue_max,
                                               "size": [ue_max[i] - ue_min[i] for i in range(3)]}},
        "edit": {"removedByFaceEllipsoid": removed_face, "removedByCowlCrop": removed_crop,
                 "keptTriangles": len(kept), "removedTriangles": len(triangles) - len(kept)},
        "fit": FIT,
        "orientation": "glTF output is authored for UE import: +X forward, +Y right, +Z up; source +Z became output +X.",
        "uv": "TEXCOORD_0 copied unchanged",
        "normals": "authored source normals inverse-transpose transformed and normalized",
        "material": {"materialCount": len(out["materials"]), "textureCount": len(out["textures"]),
                     "imageCount": len(out["images"]), "imageSha256": image_hashes,
                     "baseColorTexture": doc["materials"][0].get("pbrMetallicRoughness", {}).get("baseColorTexture"),
                     "normalTexture": doc["materials"][0].get("normalTexture"),
                     "metallicRoughnessTexture": doc["materials"][0].get("pbrMetallicRoughness", {}).get("metallicRoughnessTexture")},
        "warnings": [],
    }
    REPORT.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
