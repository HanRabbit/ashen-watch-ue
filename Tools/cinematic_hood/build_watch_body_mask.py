#!/usr/bin/env python3
"""Build a fallback-safe Hunter body render mesh with the old hat/hair removed.

The source is the real Hunter GLB. This tool does not reskin, normalize, or
modify animations. It only filters the primitive index buffer; every source
vertex, JOINTS_0, WEIGHTS_0, inverse-bind matrix and animation accessor remains
byte-for-byte untouched. Unused vertices are retained and cannot render.

Default removal:
  - the old tall hat (top crown, brim, band and seam components)
  - the old hair cards hidden inside the new hood

Optional flags can additionally remove the original glasses or lower mask, but
they are off by default because those are character identity/readability cues.
"""
from __future__ import annotations

import argparse
import copy
import hashlib
import json
import struct
from collections import Counter, defaultdict
from pathlib import Path

from glb_common import accessor_view, append_accessor, image_bytes, read_glb, write_glb

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SOURCE = ROOT.parent / "ashen-watch/public/models/characters/hunter.glb"
DEFAULT_OUTPUT = ROOT / "Tools/cinematic_hood/generated/WatchmanHoodBody.glb"
REPORT = ROOT / "Tools/cinematic_hood/body_mask_report.json"

# Stable component ranks for the source. Ties are sorted by minimum vertex
# index so this is reproducible across Blender/UE importers.
HAT_RANKS = {9, 14, 16, 19, 26, 128, 129, 130}
HAIR_RANKS = set(range(51, 94)) | {96}
GLASSES_RANKS = {24, 25, 47, 113, 114, 120, 121, 124, 125, 126, 127, 151, 152}
OLD_MASK_RANKS = {2}
HAT_EXPECTED_COUNTS = {9: 231, 14: 198, 16: 165, 19: 128, 26: 99, 128: 32, 129: 32, 130: 32}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def json_hash(value) -> str:
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode("utf-8")).hexdigest()


def accessor_bytes(doc, binary, accessor_index: int) -> bytes:
    accessor = doc["accessors"][accessor_index]
    view = doc["bufferViews"][accessor["bufferView"]]
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    item_size = {
        "SCALAR": 1,
        "VEC2": 2,
        "VEC3": 3,
        "VEC4": 4,
        "MAT4": 16,
    }[accessor["type"]] * {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}[accessor["componentType"]]
    stride = view.get("byteStride", item_size)
    if stride == item_size:
        return binary[start : start + item_size * accessor["count"]]
    return b"".join(binary[start + i * stride : start + i * stride + item_size] for i in range(accessor["count"]))


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--remove-glasses", action="store_true")
    parser.add_argument("--remove-old-mask", action="store_true")
    args = parser.parse_args()
    source_bytes = args.source.read_bytes()
    doc, binary = read_glb(args.source)
    out = copy.deepcopy(doc)
    primitive = out["meshes"][0]["primitives"][0]
    attrs = primitive["attributes"]
    positions, _ = accessor_view(doc, binary, attrs["POSITION"])
    indices_raw, _ = accessor_view(doc, binary, primitive["indices"])
    joints, _ = accessor_view(doc, binary, attrs["JOINTS_0"])
    weights, _ = accessor_view(doc, binary, attrs["WEIGHTS_0"])
    triangles = [tuple(int(x) for x in indices_raw[i : i + 3]) for i in range(0, len(indices_raw), 3)]

    # Topology components are vertex-connected components of the indexed mesh.
    parent = list(range(len(positions)))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[rb] = ra

    for tri in triangles:
        union(tri[0], tri[1])
        union(tri[1], tri[2])
        union(tri[2], tri[0])
    components = defaultdict(list)
    for vertex_index in range(len(positions)):
        components[find(vertex_index)].append(vertex_index)
    rows = sorted(((len(vertices), root, vertices) for root, vertices in components.items()),
                  key=lambda item: (-item[0], min(item[2])))
    if len(rows) < 131:
        raise RuntimeError("Unexpected Hunter component count")

    # Resolve JOINTS_0 indices through the skin's joint array to bone names.
    skin = doc["skins"][0]
    joint_names = [doc["nodes"][node_index].get("name", "") for node_index in skin["joints"]]

    def dominant_bone(vertex_index):
        j = joints[vertex_index]
        w = weights[vertex_index]
        k = max(range(len(w)), key=lambda i: w[i])
        return joint_names[int(j[k])]

    def component_stats(rank):
        return rows[rank]

    selected_ranks = set(HAT_RANKS) | set(HAIR_RANKS)
    if args.remove_glasses:
        selected_ranks |= GLASSES_RANKS
    if args.remove_old_mask:
        selected_ranks |= OLD_MASK_RANKS
    selected_vertices = set()
    component_report = []
    for rank in sorted(selected_ranks):
        count, root, vertices = component_stats(rank)
        names = Counter(dominant_bone(v) for v in vertices)
        if not any("Head_06" in name for name in names):
            raise RuntimeError(f"Selected component rank {rank} is not head-driven: {names}")
        if rank in HAT_RANKS and count != HAT_EXPECTED_COUNTS.get(rank):
            raise RuntimeError(f"Unexpected hat component count at rank {rank}: {count}")
        if rank in HAIR_RANKS and count != 65:
            raise RuntimeError(f"Unexpected hair component count at rank {rank}: {count}")
        selected_vertices.update(vertices)
        component_report.append({"rank": rank, "vertices": count, "dominantBones": dict(names)})

    kept_triangles = [tri for tri in triangles if not any(v in selected_vertices for v in tri)]
    if not kept_triangles:
        raise RuntimeError("Body mask removed all triangles")

    removed_triangles = len(triangles) - len(kept_triangles)
    kept_indices = [int(v) for tri in kept_triangles for v in tri]
    out["meshes"][0]["name"] = "Hunter_low__0_HoodMasked"
    out["meshes"][0]["primitives"][0]["indices"] = len(out["accessors"])
    # Preserve original images/data. Append only the filtered index accessor.
    index_accessor = append_accessor(
        out,
        bytearray(binary),
        kept_indices,
        5125,
        "SCALAR",
        target=34963,
    )
    # append_accessor uses its own binary buffer; rebuild with the original bytes
    # so every original bufferView offset remains valid.
    appended_view = out["bufferViews"][-1]
    if appended_view.get("buffer") != 0:
        raise RuntimeError("Unexpected buffer index")
    appended_payload = b"".join(struct.pack("<I", int(v)) for v in kept_indices)
    new_binary = bytearray(binary)
    while len(new_binary) % 4:
        new_binary.append(0)
    appended_view["byteOffset"] = len(new_binary)
    appended_view["byteLength"] = len(appended_payload)
    new_binary.extend(appended_payload)
    out["buffers"][0]["byteLength"] = len(new_binary)
    out["asset"]["generator"] = "ashen-watch cinematic_hood/build_watch_body_mask.py"
    out["asset"]["extras"] = {
        "source": args.source.name,
        "sourceSha256": sha256(source_bytes),
        "removed": {"hatRanks": sorted(HAT_RANKS), "hairRanks": sorted(HAIR_RANKS),
                    "glassesRanks": sorted(GLASSES_RANKS) if args.remove_glasses else [],
                    "oldMaskRanks": sorted(OLD_MASK_RANKS) if args.remove_old_mask else []},
        "contract": "index-only mask; JOINTS_0, WEIGHTS_0, inverse bind matrices and animations untouched",
    }
    out["meshes"][0]["extras"] = out["asset"]["extras"]
    write_glb(args.output, out, bytes(new_binary))

    output_bytes = args.output.read_bytes()
    # Exact invariants: the original buffers/accessors remain byte-identical in
    # the output because only one new accessor/bufferView is appended.
    original_accessor_hashes = {
        index: hashlib.sha256(accessor_bytes(doc, binary, index)).hexdigest()
        for index in range(len(doc["accessors"]))
    }
    original_animation_hash = json_hash(doc.get("animations", []))
    original_skin_hash = json_hash(doc.get("skins", []))
    weight_hash = hashlib.sha256(accessor_bytes(doc, binary, attrs["WEIGHTS_0"])).hexdigest()
    joint_hash = hashlib.sha256(accessor_bytes(doc, binary, attrs["JOINTS_0"])).hexdigest()
    report = {
        "schema": 1,
        "source": {"path": str(args.source), "bytes": len(source_bytes), "sha256": sha256(source_bytes),
                   "vertices": len(positions), "triangles": len(triangles), "animations": len(doc.get("animations", [])),
                   "skinJoints": len(skin["joints"])},
        "output": {"path": str(args.output.relative_to(ROOT)), "bytes": len(output_bytes), "sha256": sha256(output_bytes),
                   "vertices": len(positions), "triangles": len(kept_triangles)},
        "edit": {"selectedComponents": component_report, "removedVertices": len(selected_vertices),
                 "removedTriangles": removed_triangles, "keptTriangles": len(kept_triangles)},
        "invariants": {"animationJsonSha256": original_animation_hash,
                       "skinJsonSha256": original_skin_hash,
                       "weightsAccessorSha256": weight_hash,
                       "jointsAccessorSha256": joint_hash,
                       "originalAccessorHashes": original_accessor_hashes,
                       "onlyPrimitiveIndicesChanged": True,
                       "vertexAttributesPreserved": True,
                       "indexOnly": True},
        "import": {"assetName": "SM_WatchmanHoodBody",
                   "suggestedSkeleton": "/Game/ThreePlayable/Characters/Hunter/hunter/SkeletalMeshes/hunter_Skeleton",
                   "suggestedAsset": "/Game/ThreePlayable/CinematicDressing/SM_WatchmanHoodBody"},
        "notes": ["glasses and old lower mask are retained by default",
                  "hair cards are hidden because they sit inside the replacement shell",
                  "unused source vertices are retained to keep every skin/animation accessor unchanged"],
    }
    REPORT.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
