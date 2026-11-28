#!/usr/bin/env python3
"""Create alpha-section GLB subsets for ThreePlayable's oversized meshes.

This is an offline, deterministic tool. It retains every authored vertex
attribute and triangle index from the selected source primitives by referencing
the original accessors/bufferViews verbatim. Only placeholder glTF materials are
emitted; UE rebinds the imported slots to the original ThreeOriginal MIs.
"""
from __future__ import annotations

import hashlib
import json
import struct
from pathlib import Path
from typing import Any

PROJECT = Path(__file__).resolve().parents[2]
SOURCE = PROJECT / "SourceArt/three"
OUT = PROJECT / "Saved/CinematicGeometry/sections"
MANIFEST = PROJECT / "Saved/CinematicGeometry/sections.json"
TARGET_ROOT = "/Game/ThreePlayable/Scene/Nanite"

LAYERS = {
    "architecture": {
        "glb": "architecture.glb",
        "node": "SM_architecture",
        "ue_mesh": "/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture",
        "material_root": "/Game/ThreeOriginal/architecture/architecture/Materials",
        "targets": {
            "opaque": f"{TARGET_ROOT}/SM_AW_Scene_Architecture_OpaqueNanite",
            "nonopaque": f"{TARGET_ROOT}/SM_AW_Scene_Architecture_NonOpaque",
        },
    },
    "floors": {
        "glb": "floors.glb",
        "node": "SM_floors",
        "ue_mesh": "/Game/ThreeOriginal/floors/floors/StaticMeshes/floors",
        "material_root": "/Game/ThreeOriginal/floors/floors/Materials",
        "targets": {
            "opaque": f"{TARGET_ROOT}/SM_AW_Scene_Floors_OpaqueNanite",
        },
    },
    "landmarks": {
        "glb": "landmarks.glb",
        "node": "SM_landmarks",
        "ue_mesh": "/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks",
        "material_root": "/Game/ThreeOriginal/landmarks/landmarks/Materials",
        "targets": {
            "opaque": f"{TARGET_ROOT}/SM_AW_Scene_Landmarks_OpaqueNanite",
            "nonopaque": f"{TARGET_ROOT}/SM_AW_Scene_Landmarks_NonOpaque",
        },
    },
    "furniture": {
        "glb": "furniture.glb",
        "node": "SM_furniture",
        "ue_mesh": "/Game/ThreeOriginal/furniture/furniture/StaticMeshes/furniture",
        "material_root": "/Game/ThreeOriginal/furniture/furniture/Materials",
        "targets": {
            "opaque": f"{TARGET_ROOT}/SM_AW_Scene_Furniture_OpaqueNanite",
            "nonopaque": f"{TARGET_ROOT}/SM_AW_Scene_Furniture_NonOpaque",
        },
    },
}


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def read_glb(path: Path) -> tuple[dict[str, Any], bytes, bytes]:
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF" and version == 2 and total == len(raw), f"Bad GLB header: {path}")
    offset = 12
    doc = None
    binary = b""
    while offset < total:
        length, chunk_type = struct.unpack_from("<II", raw, offset)
        payload = raw[offset + 8 : offset + 8 + length]
        require(offset + 8 + length <= total, f"Truncated GLB chunk: {path}")
        if chunk_type == 0x4E4F534A:
            doc = json.loads(payload.decode("utf-8").rstrip("\x00 "))
        elif chunk_type == 0x004E4942:
            binary = payload
        offset += 8 + length
    require(doc is not None and binary, f"Missing JSON/binary chunk: {path}")
    return doc, binary, raw


def write_glb(path: Path, doc: dict[str, Any], binary: bytes) -> None:
    json_payload = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    json_payload += b" " * (-len(json_payload) % 4)
    binary_payload = binary + b"\x00" * (-len(binary) % 4)
    total = 12 + 8 + len(json_payload) + 8 + len(binary_payload)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as stream:
        stream.write(struct.pack("<4sII", b"glTF", 2, total))
        stream.write(struct.pack("<II", len(json_payload), 0x4E4F534A))
        stream.write(json_payload)
        stream.write(struct.pack("<II", len(binary_payload), 0x004E4942))
        stream.write(binary_payload)


def placeholder_material(material: dict[str, Any]) -> dict[str, Any]:
    pbr = material.get("pbrMetallicRoughness", {})
    out = {
        "name": material.get("name", "Material"),
        "alphaMode": material.get("alphaMode", "OPAQUE"),
        "doubleSided": bool(material.get("doubleSided", False)),
        "pbrMetallicRoughness": {
            "baseColorFactor": pbr.get("baseColorFactor", [1, 1, 1, 1]),
            "metallicFactor": pbr.get("metallicFactor", 0.0),
            "roughnessFactor": pbr.get("roughnessFactor", 1.0),
        },
    }
    if "alphaCutoff" in material:
        out["alphaCutoff"] = material["alphaCutoff"]
    return out


def primitive_record(doc: dict[str, Any], primitive: dict[str, Any], material: dict[str, Any]) -> dict[str, Any]:
    indices = primitive.get("indices", primitive["attributes"]["POSITION"])
    triangles = int(doc["accessors"][indices]["count"]) // 3
    position = doc["accessors"][primitive["attributes"]["POSITION"]]
    return {
        "triangles": triangles,
        "material_original": int(primitive["material"]),
        "material_name": material.get("name", ""),
        "alpha_mode": material.get("alphaMode", "OPAQUE"),
        "attributes": sorted(primitive.get("attributes", {}).keys()),
        "position_min_gltf": position.get("min"),
        "position_max_gltf": position.get("max"),
    }


def union_bounds(records: list[dict[str, Any]]) -> dict[str, list[float] | None]:
    mins = [r["position_min_gltf"] for r in records if r.get("position_min_gltf")]
    maxs = [r["position_max_gltf"] for r in records if r.get("position_max_gltf")]
    if not mins or not maxs:
        return {"min": None, "max": None}
    return {
        "min": [min(float(v[i]) for v in mins) for i in range(3)],
        "max": [max(float(v[i]) for v in maxs) for i in range(3)],
    }


def split_layer(layer: str, spec: dict[str, Any]) -> dict[str, Any]:
    source_path = SOURCE / spec["glb"]
    doc, binary, raw = read_glb(source_path)
    require(len(doc.get("meshes", [])) == 1, f"{layer}: expected one source mesh")
    require(len(doc.get("nodes", [])) == 1 and len(doc.get("scenes", [])) == 1, f"{layer}: expected one source node")
    node = doc["nodes"][0]
    require(node.get("mesh") == 0 and not node.get("children"), f"{layer}: unexpected node hierarchy")
    require(not any(k in node for k in ("matrix", "translation", "rotation", "scale")), f"{layer}: source node must remain untransformed")
    require(node.get("name") == spec["node"], f"{layer}: source node name drift {node.get('name')}")

    primitives = doc["meshes"][0]["primitives"]
    materials = doc.get("materials", [])
    buckets: dict[str, list[int]] = {"opaque": [], "nonopaque": []}
    for index, primitive in enumerate(primitives):
        material_index = int(primitive["material"])
        alpha_mode = materials[material_index].get("alphaMode", "OPAQUE")
        buckets["opaque" if alpha_mode == "OPAQUE" else "nonopaque"].append(index)

    require(buckets["opaque"], f"{layer}: no opaque primitives")
    used_original = sorted({
        int(primitives[index]["material"])
        for indices in buckets.values()
        for index in indices
    })
    material_local = {original: local for local, original in enumerate(used_original)}
    output_materials = [placeholder_material(materials[original]) for original in used_original]

    output_meshes: list[dict[str, Any]] = []
    output_nodes: list[dict[str, Any]] = []
    variant_records: list[dict[str, Any]] = []
    for variant, indices in buckets.items():
        if not indices:
            continue
        target = spec["targets"].get(variant)
        require(target is not None, f"{layer}: no target path for {variant}")
        node_name = f"{spec['node']}_{'Opaque' if variant == 'opaque' else 'NonOpaque'}"
        mesh_index = len(output_meshes)
        output_primitives = []
        primitive_records = []
        for index in indices:
            primitive = json.loads(json.dumps(primitives[index]))
            original = int(primitive["material"])
            primitive["material"] = material_local[original]
            output_primitives.append(primitive)
            primitive_records.append(primitive_record(doc, primitives[index], materials[original]))
        output_meshes.append({"name": node_name, "primitives": output_primitives})
        output_nodes.append({"name": node_name, "mesh": mesh_index})
        variant_records.append({
            "variant": variant,
            "target": target,
            "node": node_name,
            "primitives": primitive_records,
            "triangles": sum(r["triangles"] for r in primitive_records),
            "primitive_count": len(primitive_records),
            "material_names": [r["material_name"] for r in primitive_records],
            "unique_material_names": sorted({r["material_name"] for r in primitive_records}),
            "attributes": sorted({a for r in primitive_records for a in r["attributes"]}),
            "bounds_gltf": union_bounds(primitive_records),
            "nanite": variant == "opaque",
        })

    scene_name = output_nodes[0]["name"] if len(output_nodes) == 1 else f"{layer}_sections"
    out_doc = {
        "asset": {"version": "2.0", "generator": "AshenWatch Three section splitter"},
        "scene": 0,
        "scenes": [{"name": scene_name, "nodes": list(range(len(output_nodes)))}],
        "nodes": output_nodes,
        "meshes": output_meshes,
        "materials": output_materials,
        "accessors": doc["accessors"],
        "bufferViews": doc["bufferViews"],
        "buffers": doc["buffers"],
    }
    output_path = OUT / f"{layer}.sections.glb"
    write_glb(output_path, out_doc, binary)
    return {
        "layer": layer,
        "source_glb": str(source_path),
        "source_ue_mesh": spec["ue_mesh"],
        "source_glb_sha256": hashlib.sha256(raw).hexdigest(),
        "source_materials_root": spec["material_root"],
        "source_material_names": [materials[i].get("name", "") for i in used_original],
        "source_material_indices": used_original,
        "source_has_tangent_attribute": any("TANGENT" in p.get("attributes", {}) for p in primitives),
        "generated_glb": str(output_path),
        "generated_glb_sha256": hashlib.sha256(output_path.read_bytes()).hexdigest(),
        "variants": variant_records,
    }


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    records = [split_layer(layer, spec) for layer, spec in LAYERS.items()]
    payload = {
        "version": 1,
        "well_untouched": True,
        "maps_untouched": ["/Game/Maps/ThreeOriginal", "/Game/Maps/ThreePlayable", "/Game/Maps/Blockout"],
        "note": "Primitive accessors are copied by reference; no UV/normal/color/index data is rewritten.",
        "layers": records,
    }
    MANIFEST.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    for record in records:
        for variant in record["variants"]:
            print(
                "ASH_SECTION_GLB "
                f"{record['layer']} {variant['variant']} tris={variant['triangles']} "
                f"prims={variant['primitive_count']} nanite={variant['nanite']} "
                f"attrs={','.join(variant['attributes'])} -> {record['generated_glb']}"
            )
    print(f"ASH_SECTION_GLB_OK {MANIFEST}")


if __name__ == "__main__":
    main()
