#!/usr/bin/env python3
"""Offline GreywackeCrest landing fit against the authored Scenery.glb heightfield.

No Unreal process is started. The output is the placement authority for the
map-scoped read-only runtime function in AshHorizonCrest.cpp.
"""
from __future__ import annotations

import json
import math
import struct
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "SourceArt/cinematic_dressing/GreywackeCrest.glb"
SCENERY = ROOT / "SourceArt/three/scenery/Scenery.glb"
OUT = Path(__file__).resolve().parent / "generated/greywacke_crest_placement.json"

UE_ASSET = "/Game/ThreePlayable/CinematicDressing/SM_GreywackeCrest"
MARKER = "AshHorizonCrest_Greywacke"
TARGET_X_CM = 42000.0
TARGET_Y_CM = 10000.0
YAW_DEG = -70.0
UNIFORM_SCALE = 84.0
EMBED_M = 1.65

COMPONENT_TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16,
                   5123: np.uint16, 5125: np.uint32, 5126: np.float32}
TYPE_COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    assert magic == b"glTF" and version == 2 and total == len(raw), path
    offset = 12
    doc = None
    binary = None
    while offset < total:
        length, kind = struct.unpack_from("<II", raw, offset)
        payload = raw[offset + 8:offset + 8 + length]
        if kind == 0x4E4F534A:
            doc = json.loads(payload.decode("utf-8").rstrip("\x00 "))
        elif kind == 0x004E4942 and binary is None:
            binary = payload
        offset += 8 + length
    assert doc is not None and binary is not None, path
    return doc, binary


def accessor(doc, binary, index: int) -> np.ndarray:
    a = doc["accessors"][index]
    v = doc["bufferViews"][a["bufferView"]]
    dims = TYPE_COMPONENTS[a["type"]]
    dtype = np.dtype(COMPONENT_TYPES[a["componentType"]])
    start = int(v.get("byteOffset", 0)) + int(a.get("byteOffset", 0))
    stride = int(v.get("byteStride", dtype.itemsize * dims))
    return np.ndarray((a["count"], dims), dtype=dtype, buffer=binary,
                      offset=start, strides=(stride, dtype.itemsize)).copy()


def mesh_positions(path: Path) -> np.ndarray:
    doc, binary = read_glb(path)
    mesh_index = int(doc["nodes"][0]["mesh"])
    primitive = doc["meshes"][mesh_index]["primitives"][0]
    return accessor(doc, binary, primitive["attributes"]["POSITION"]).astype(np.float64)


def to_ue_cm(points_m: np.ndarray) -> np.ndarray:
    return np.column_stack((100.0 * points_m[:, 0], 100.0 * points_m[:, 2], 100.0 * points_m[:, 1]))


def rotate_xy(points_cm: np.ndarray, yaw_deg: float) -> np.ndarray:
    a = math.radians(yaw_deg)
    c, s = math.cos(a), math.sin(a)
    out = np.array(points_cm, dtype=np.float64, copy=True)
    out[:, 0] = c * points_cm[:, 0] - s * points_cm[:, 1]
    out[:, 1] = s * points_cm[:, 0] + c * points_cm[:, 1]
    return out


class Terrain:
    def __init__(self, path: Path):
        doc, binary = read_glb(path)
        triangles = []
        for node in doc["nodes"]:
            mesh_index = int(node["mesh"])
            if mesh_index >= 16:
                continue
            for primitive in doc["meshes"][mesh_index]["primitives"]:
                p = accessor(doc, binary, primitive["attributes"]["POSITION"]).astype(np.float64)
                idx = accessor(doc, binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
                triangles.append(p[idx])
        self.triangles = np.concatenate(triangles)
        self.cell = 10.0
        self.buckets = {}
        for i, tri in enumerate(self.triangles):
            x0, x1 = tri[:, 0].min(), tri[:, 0].max()
            z0, z1 = tri[:, 2].min(), tri[:, 2].max()
            for gx in range(math.floor(x0 / self.cell), math.floor(x1 / self.cell) + 1):
                for gz in range(math.floor(z0 / self.cell), math.floor(z1 / self.cell) + 1):
                    self.buckets.setdefault((gx, gz), []).append(i)

    def height_m(self, x_m: float, y_m: float) -> float:
        hits = []
        for i in self.buckets.get((math.floor(x_m / self.cell), math.floor(y_m / self.cell)), ()):
            a, b, c = self.triangles[i]
            v0, v1 = b - a, c - a
            q = np.array([x_m, y_m]) - a[[0, 2]]
            den = v0[0] * v1[2] - v1[0] * v0[2]
            if abs(den) < 1e-12:
                continue
            u = (q[0] * v1[2] - v1[0] * q[1]) / den
            v = (v0[0] * q[1] - q[0] * v0[2]) / den
            if u >= -1e-7 and v >= -1e-7 and u + v <= 1.0 + 1e-7:
                hits.append(float(a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1])))
        return max(hits) if hits else float("nan")


def camera(name, eye, look, width=1600, height=900):
    hfov = math.degrees(2.0 * math.atan(math.tan(math.radians(55.0 / 2.0)) * 16.0 / 9.0))
    return {"name": name, "eye_cm": list(eye), "look_cm": list(look),
            "hfov_deg": hfov, "width": width, "height": height}


def main() -> None:
    source = mesh_positions(SOURCE)
    source_ue = to_ue_cm(source)
    bounds = np.array([source_ue.min(axis=0), source_ue.max(axis=0)])
    center = (bounds[0] + bounds[1]) * 0.5
    terrain = Terrain(SCENERY)

    # Fit the whole *transformed* lower skirt, not the central sample or a hard-coded elevation.
    # Interpolate the actual triangles in groups, not a nearest-height or flat platform proxy.
    local = rotate_xy(source_ue * UNIFORM_SCALE, YAW_DEG)
    centre_xy = rotate_xy(np.array([center]), YAW_DEG)[0, :2]*UNIFORM_SCALE
    xy = np.array([TARGET_X_CM,TARGET_Y_CM])-centre_xy
    skirt = np.unique(local[local[:,2] <= local[:,2].min() + .12*np.ptp(local[:,2])],axis=0)
    points = (skirt[:,:2]+xy)/100.; heights = np.full(len(points), -np.inf)
    cells=np.floor(points/terrain.cell).astype(int)
    for pair in np.unique(cells,axis=0):
        ids=np.flatnonzero((cells==pair).all(axis=1)); q=points[ids]; h=heights[ids].copy()
        for i in terrain.buckets.get(tuple(pair),()):
            a,b,c=terrain.triangles[i]; v0=b-a;v1=c-a;den=v0[0]*v1[2]-v1[0]*v0[2]
            if abs(den)<1e-12: continue
            dx=q[:,0]-a[0];dy=q[:,1]-a[2];u=(dx*v1[2]-v1[0]*dy)/den;v=(v0[0]*dy-dx*v0[2])/den
            good=(u>=-1e-7)&(v>=-1e-7)&(u+v<=1+1e-7)
            h[good]=np.maximum(h[good], a[1]+u[good]*v0[1]+v[good]*v1[1])
        heights[ids]=h
    assert len(skirt)>1000 and np.isfinite(heights).all()
    z=float(np.min(heights*100-skirt[:,2])) - EMBED_M*100
    actor_location=np.array([*xy,z]);world=local+actor_location;bottom_cm=world[:,2].min()
    terrain_min=float(heights.min()); terrain_max=float(heights.max())
    gap=(skirt[:,2]+z)/100-heights;assert gap.max()<=-EMBED_M+1e-5
    peak=world[np.argmax(world[:,2])];emerges=peak[2]/100-terrain.height_m(*(peak[:2]/100));assert emerges>15.
    result={'version':2,'source_glb':str(SOURCE.relative_to(ROOT)),'source_sha256':__import__('hashlib').sha256(SOURCE.read_bytes()).hexdigest(),'source_vertices':len(source),'ue_asset':UE_ASSET,'placement':{'location_cm':actor_location.tolist(),'yaw_deg':YAW_DEG,'uniform_scale':UNIFORM_SCALE,'world_bounds_cm':{'min':world.min(axis=0).tolist(),'max':world.max(axis=0).tolist()}},'landing':{'method':'barycentric original ground for every distinct vertex in the lowest 12% of transformed relief','footprint_samples':len(skirt),'terrain_min_m':terrain_min,'terrain_max_m':terrain_max,'embed_m':EMBED_M,'highest_skirt_minus_ground_m':float(gap.max()),'peak_above_local_ground_m':float(emerges)},'visual_acceptance':'See the final cooked extra/crest-panorama and crest-parapet; no old projection numbers carried forward.'}
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print("HORIZON_CREST_FIT_OK")
    print(f"actor_location_cm={actor_location.tolist()}")
    print(f"terrain_m={terrain_min:.6f}..{terrain_max:.6f}; bottom_cm={bottom_cm:.6f}")
    print(OUT)


if __name__ == "__main__":
    main()
