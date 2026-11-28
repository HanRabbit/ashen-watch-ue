#!/usr/bin/env python3
"""Extract the two physical west chapel glass openings from landmarks.glb.

Offline only. Material 2 is the authored BLEND glazing sheet; material 1 is the
alpha-tested lead cames. We group glass triangles into connected components,
select the two west-wall clusters used by AshChapelDaylight, and write their
geometry, source-material alpha, wall-side clearance, sun-gate and reference-view
evidence to windows.json.
"""
from __future__ import annotations

import base64
import csv
import io
import json
import math
import re
import struct
from pathlib import Path

import numpy as np

try:
    from PIL import Image
except ImportError:  # pragma: no cover - only affects the optional alpha audit
    Image = None

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "SourceArt/three/landmarks.glb"
OUT = Path(__file__).resolve().parent / "windows.json"
SOURCE_CPP = ROOT / "Source/AshenWatch/Private/AshChapelDaylight.cpp"
ATMOSPHERE_SOURCE = ROOT / "Source/AshenWatch/Private/AshAtmosphereTypes.cpp"
VIEWS = ROOT / "Saved/CinematicReview/chancel-probe-221000/views.csv"
CT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def read_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    assert magic == b"glTF" and version == 2 and total == len(raw)
    offset, doc, binary = 12, None, b""
    while offset < total:
        length, chunk = struct.unpack_from("<II", raw, offset)
        payload = raw[offset + 8 : offset + 8 + length]
        if chunk == 0x4E4F534A:
            doc = json.loads(payload.decode().rstrip("\x00 "))
        elif chunk == 0x004E4942:
            binary = payload
        offset += 8 + length
    assert doc is not None and binary
    return doc, binary


def accessor(doc, binary, index):
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    dims = NC[a["type"]]
    dtype = np.dtype(CT[a["componentType"]])
    start = int(view.get("byteOffset", 0)) + int(a.get("byteOffset", 0))
    stride = int(view.get("byteStride", dtype.itemsize * dims))
    value = np.ndarray((a["count"], dims), dtype=dtype, buffer=binary, offset=start, strides=(stride, dtype.itemsize)).copy()
    return value.reshape(-1) if dims == 1 else value


def components(positions, triangles, weld=1e-4):
    keys = np.round(positions / weld).astype(np.int64)
    unique = {}
    welded = np.empty(len(keys), dtype=np.int64)
    for i, key in enumerate(map(tuple, keys)):
        if key not in unique:
            unique[key] = len(unique)
        welded[i] = unique[key]
    parent = np.arange(len(unique), dtype=np.int64)

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return int(x)

    def union(a, b):
        a, b = find(a), find(b)
        if a != b:
            parent[b] = a

    for tri in welded[triangles]:
        union(int(tri[0]), int(tri[1]))
        union(int(tri[0]), int(tri[2]))
    roots = np.array([find(int(v)) for v in welded])
    root_by_tri = roots[triangles[:, 0]]
    result = []
    for root in np.unique(root_by_tri):
        tri = triangles[root_by_tri == root]
        verts = np.unique(tri)
        p = positions[verts]
        area_normal = np.cross(positions[tri[:, 1]] - positions[tri[:, 0]], positions[tri[:, 2]] - positions[tri[:, 0]]).sum(axis=0)
        length = np.linalg.norm(area_normal)
        normal = area_normal / length if length > 1e-12 else np.zeros(3)
        result.append({
            "triangles": tri,
            "vertices": verts,
            "min": p.min(axis=0),
            "max": p.max(axis=0),
            "center": (p.min(axis=0) + p.max(axis=0)) * 0.5,
            "normal": normal,
        })
    return result


def ue_point(p):
    # glTF source (x, y-up, z) -> UE (x, z, y) * 100.
    return [100.0 * float(p[0]), 100.0 * float(p[2]), 100.0 * float(p[1])]


def image_bytes(doc, binary, image_index):
    image = doc["images"][image_index]
    if "bufferView" in image:
        view = doc["bufferViews"][image["bufferView"]]
        start = int(view.get("byteOffset", 0))
        return binary[start : start + int(view["byteLength"])], image
    uri = image.get("uri", "")
    if uri.startswith("data:"):
        return base64.b64decode(uri.split(",", 1)[1]), image
    if uri:
        return (SOURCE.parent / uri).read_bytes(), image
    raise ValueError(f"image {image_index} has no payload")


def alpha_evidence(doc, binary, material):
    pbr = material.get("pbrMetallicRoughness", {})
    texture_ref = pbr.get("baseColorTexture")
    if not texture_ref:
        return {"present": False}
    texture = doc["textures"][int(texture_ref["index"])]
    image_index = int(texture["source"])
    payload, image = image_bytes(doc, binary, image_index)
    result = {
        "present": True,
        "texture_index": int(texture_ref["index"]),
        "image_index": image_index,
        "mime_type": image.get("mimeType", ""),
    }
    if Image is None:
        result["alpha_audit"] = "Pillow unavailable"
        return result
    rgba = np.asarray(Image.open(io.BytesIO(payload)).convert("RGBA"))
    alpha = rgba[:, :, 3]
    unique = np.unique(alpha)
    result.update({
        "width": int(rgba.shape[1]),
        "height": int(rgba.shape[0]),
        "alpha_min": int(unique.min()),
        "alpha_max": int(unique.max()),
        "alpha_unique_values": [int(v) for v in unique[:16]],
        "alpha_unique_count": int(len(unique)),
        "alpha_all_255": bool(np.all(alpha == 255)),
    })
    return result


def ascii_strings(path):
    if not path.exists():
        return []
    data = path.read_bytes()
    return sorted(set(m.group(0).decode("ascii", "ignore") for m in re.finditer(rb"[\x20-\x7e]{4,}", data)))


def ue_material_evidence():
    material_path = ROOT / "Content/ThreeOriginal/landmarks/landmarks/Materials/landmarks_2.uasset"
    mesh_path = ROOT / "Content/ThreePlayable/Scene/Nanite/SM_AW_Scene_Landmarks_NonOpaque.uasset"
    strings = ascii_strings(material_path)
    mesh_strings = ascii_strings(mesh_path)
    parent = sorted(set(s for s in strings if "MI_Default" in s or "/InterchangeAssets/" in s))
    blend = sorted(set(s for s in strings if "BLEND_" in s))
    slots = sorted(set(s for s in mesh_strings if "landmarks_1" in s or "landmarks_2" in s))
    return {
        "material_package": str(material_path),
        "material_package_exists": material_path.exists(),
        "parent_candidates": parent,
        "blend_mode_candidates": blend,
        "nonopaque_mesh": str(mesh_path),
        "material_slot_candidates": slots,
        "audit_method": "offline uasset string scan; not a live UE material-graph inspection",
    }


def stone_face_evidence(stone_positions, glass_min, glass_max):
    # Keep the sample local to the aperture; max x is the stone's nave-side face.
    mask = (
        (stone_positions[:, 0] >= glass_min[0] - 0.6)
        & (stone_positions[:, 0] <= glass_max[0] + 0.4)
        & (stone_positions[:, 1] >= glass_min[1] - 0.5)
        & (stone_positions[:, 1] <= glass_max[1] + 0.5)
        & (stone_positions[:, 2] >= glass_min[2] - 0.5)
        & (stone_positions[:, 2] <= glass_max[2] + 0.5)
    )
    local = stone_positions[mask]
    if not len(local):
        return None
    face_x = float(local[:, 0].max())
    return {
        "sample_points": int(len(local)),
        "sample_x_range_gltf": [float(local[:, 0].min()), face_x],
        "nave_face_x_gltf": face_x,
        "nave_face_x_ue_cm": 100.0 * face_x,
    }


def parse_number(block, pattern):
    match = re.search(pattern, block)
    return float(match.group(1)) if match else None


def parse_sky_keys():
    text = ATMOSPHERE_SOURCE.read_text()
    names = ("MorningKey", "DayKey", "DuskKey", "NightKey")
    result = []
    for name in names:
        start = text.find(f"const FAshAtmosphereSkyKey {name} =")
        end = text.find("}();", start)
        if start < 0 or end < 0:
            continue
        block = text[start:end]
        vector_match = re.search(r"K\.SunDirection\s*=\s*FromRenderDirection\(([^)]*)\);", block)
        if not vector_match:
            continue
        render = [float(v) for v in vector_match.group(1).split(",")]
        result.append({
            "key": name.removesuffix("Key").lower(),
            "sun_direction_render": render,
            "sun_direction_ue": [render[0], render[2], render[1]],
            "sun_intensity": parse_number(block, r"K\.SunIntensity\s*=\s*([0-9.]+)f") or 0.0,
            "star_intensity": parse_number(block, r"K\.StarIntensity\s*=\s*([0-9.]+)f") or 0.0,
            "key_presence": parse_number(block, r"K\.KeyPresence\s*=\s*([0-9.]+)f") or 1.0,
        })
    return result


def smooth01(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def sun_angle_evidence():
    outward = np.array([-1.0, 0.0, 0.0])
    rows = []
    for key in parse_sky_keys():
        direction = np.array(key["sun_direction_ue"], dtype=float)
        direction /= max(np.linalg.norm(direction), 1e-12)
        dot = float(np.dot(outward, direction))
        align = float(smooth01(0.08, 0.42, dot))
        elevation = float(smooth01(0.04, 0.22, direction[2]))
        night = 1.0 - float(smooth01(0.40, 0.65, key["star_intensity"]))
        sun_strength = float(np.clip(key["sun_intensity"] / 8.0, 0.0, 1.5))
        amount = align * elevation * night * sun_strength * float(np.clip(key["key_presence"], 0.0, 1.0))
        rows.append({
            **key,
            "angle_from_west_outward_deg": float(np.degrees(np.arccos(np.clip(dot, -1.0, 1.0)))),
            "sun_elevation_deg": float(np.degrees(np.arcsin(np.clip(direction[2], -1.0, 1.0)))),
            "west_outward_dot": dot,
            "west_facing": dot > 0.0,
            "spot_amount": amount,
            "spot_enabled": amount > 0.005,
        })
    return rows


def reference_view_evidence(center_ue, outward_ue):
    if not VIEWS.exists():
        return []
    outward = np.array(outward_ue, dtype=float)
    center = np.array(center_ue, dtype=float)
    result = []
    with VIEWS.open(newline="") as handle:
        rows = csv.reader(line for line in handle if not line.startswith("#"))
        for row in rows:
            if len(row) < 8 or row[0] not in {"nave", "chapel"}:
                continue
            eye = np.array([float(v) for v in row[1:4]])
            look = np.array([float(v) for v in row[4:7]])
            forward = look - eye
            to_center = center - eye
            forward_len = np.linalg.norm(forward)
            center_len = np.linalg.norm(to_center)
            if forward_len < 1e-9 or center_len < 1e-9:
                continue
            angle = float(np.degrees(np.arccos(np.clip(np.dot(forward / forward_len, to_center / center_len), -1.0, 1.0))))
            forward_h = forward[:2] / max(np.linalg.norm(forward[:2]), 1e-12)
            center_h = to_center[:2] / max(np.linalg.norm(to_center[:2]), 1e-12)
            horizontal_angle = float(np.degrees(np.arccos(np.clip(np.dot(forward_h, center_h), -1.0, 1.0))))
            side_dot = float(np.dot(outward, (eye - center) / center_len))
            result.append({
                "name": row[0],
                "eye_ue_cm": eye.tolist(),
                "opening_distance_cm": float(center_len),
                "camera_forward_to_opening_deg": angle,
                "camera_forward_horizontal_deg": horizontal_angle,
                "horizontal_half_fov_deg": float(row[7]) * 0.5,
                "within_horizontal_fov": horizontal_angle <= float(row[7]) * 0.5,
                "opening_outward_dot_to_eye": side_dot,
                "camera_side": "nave" if side_dot < 0.0 else "exterior" if side_dot > 0.0 else "plane",
            })
    return result


def main():
    doc, binary = read_glb(SOURCE)
    primitive = doc["meshes"][0]["primitives"][2]
    material = doc["materials"][primitive["material"]]
    assert material["alphaMode"] == "BLEND"
    pos = accessor(doc, binary, primitive["attributes"]["POSITION"]).astype(np.float64)
    idx = accessor(doc, binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
    stone_pos = accessor(doc, binary, doc["meshes"][0]["primitives"][0]["attributes"]["POSITION"]).astype(np.float64)
    parsed = components(pos, idx)
    west = [c for c in parsed if 13.2 <= c["center"][0] <= 13.6 and c["center"][2] < 0.0]
    # The large west window (several glass pieces) and the adjacent narrow light.
    groups = {
        "WestGreat": [c for c in west if -18.6 <= c["center"][2] <= -14.4],
        "WestLancet": [c for c in west if -13.5 <= c["center"][2] <= -12.0],
    }
    output = {
        "source": str(SOURCE),
        "material": 2,
        "material_name": material.get("name"),
        "alpha_mode": material.get("alphaMode"),
        "material_texture": alpha_evidence(doc, binary, material),
        "ue_material_audit": ue_material_evidence(),
        "sun_angles": sun_angle_evidence(),
        "windows": {},
    }
    clearance_cm = 36.0
    match = re.search(r"WestInteriorClearanceCm\s*=\s*([0-9.]+)f", SOURCE_CPP.read_text())
    if match:
        clearance_cm = float(match.group(1))
    for name, pieces in groups.items():
        assert pieces, f"{name}: no glass components"
        tri = np.concatenate([p["triangles"] for p in pieces], axis=0)
        verts = np.unique(tri)
        p = pos[verts]
        mn, mx = p.min(axis=0), p.max(axis=0)
        center = (mn + mx) * 0.5
        area_normal = np.cross(pos[tri[:, 1]] - pos[tri[:, 0]], pos[tri[:, 2]] - pos[tri[:, 0]]).sum(axis=0)
        area_normal /= max(np.linalg.norm(area_normal), 1e-12)
        stone = stone_face_evidence(stone_pos, mn, mx)
        center_ue = ue_point(center)
        source_center_ue = [center_ue[0] + clearance_cm, center_ue[1], center_ue[2]]
        output["windows"][name] = {
            "glass_components": len(pieces),
            "triangles": int(len(tri)),
            "bounds_gltf": {"min": mn.tolist(), "max": mx.tolist()},
            "center_gltf": center.tolist(),
            "center_ue_cm": center_ue,
            "normal_gltf": area_normal.tolist(),
            "outward_ue": [-1.0, 0.0, 0.0],
            "stone": stone,
            "glass_to_nave_face_cm": (100.0 * (stone["nave_face_x_gltf"] - center[0])) if stone else None,
            "interior_clearance_cm": clearance_cm,
            "inward_ue": [1.0, 0.0, 0.0],
            "source_center_ue_cm": source_center_ue,
            "reference_views": reference_view_evidence(center_ue, [-1.0, 0.0, 0.0]),
        }
        print(name, "components", len(pieces), "tris", len(tri), "ue_center", ue_point(center), "normal", area_normal.tolist())
    OUT.write_text(json.dumps(output, indent=2) + "\n")
    print("WINDOWS", OUT)


if __name__ == "__main__":
    main()
