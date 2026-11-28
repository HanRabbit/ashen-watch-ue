#!/usr/bin/env python3
"""Shared, offline-only geometry helpers for the RidgeCrag integration.

Coordinates:
  * GLB/source: right-handed, Y-up, metres.
  * UE: left-handed, Z-up, centimetres.  GLB (x, y, z) maps to UE (x, z, y).
  * Blender review: right-handed, Z-up.  UE (x, y, z) maps to (x, -y, z).

No Unreal process is started here.  The functions are deliberately independent
from the existing keep fitter so the crag can be reviewed without mutating the
keep transaction or any map/material asset.
"""
from __future__ import annotations

import hashlib
import json
import math
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Sequence

import numpy as np
from scipy.interpolate import LinearNDInterpolator
from scipy.ndimage import binary_dilation

PROJECT = Path(__file__).resolve().parents[2]
SOURCE_CRAG = PROJECT / "SourceArt/cinematic_dressing/RidgeCrag.glb"
SOURCE_KEEP = PROJECT / "SourceArt/cinematic_dressing/RidgeKeep.glb"
SOURCE_SCENERY = PROJECT / "SourceArt/three/scenery/Scenery.glb"
KEEP_PLACEMENT = PROJECT / "Tools/cinematic_keep/generated/ridge_keep_placement.json"
OUT_DIR = Path(__file__).resolve().parent / "generated"

_COMPONENT_TYPES = {
    5120: np.int8,
    5121: np.uint8,
    5122: np.int16,
    5123: np.uint16,
    5125: np.uint32,
    5126: np.float32,
}
_DIMS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def read_glb(path: Path) -> tuple[dict, bytes, bytes]:
    raw = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", raw, 0)
    require(magic == b"glTF" and version == 2 and total == len(raw), f"Bad GLB: {path}")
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
    require(doc is not None and binary, f"Missing GLB chunks: {path}")
    return doc, binary, raw


def accessor(doc: dict, binary: bytes, index: int) -> np.ndarray:
    a = doc["accessors"][index]
    view = doc["bufferViews"][a["bufferView"]]
    dims = _DIMS[a["type"]]
    dtype = np.dtype(_COMPONENT_TYPES[a["componentType"]])
    start = int(view.get("byteOffset", 0)) + int(a.get("byteOffset", 0))
    stride = int(view.get("byteStride", dtype.itemsize * dims))
    arr = np.ndarray(
        (a["count"], dims),
        dtype=dtype,
        buffer=binary,
        offset=start,
        strides=(stride, dtype.itemsize),
    ).copy()
    require(len(arr) == a["count"], f"Bad accessor {index}")
    return arr


def _quat_matrix(q: Sequence[float]) -> np.ndarray:
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w)
    require(n > 1e-12, "Degenerate glTF quaternion")
    x, y, z, w = x / n, y / n, z / n, w / n
    return np.array(
        [
            [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
        ],
        dtype=np.float64,
    )


def node_matrix(node: dict) -> np.ndarray:
    if "matrix" in node:
        # glTF matrices are column-major.
        return np.asarray(node["matrix"], dtype=np.float64).reshape(4, 4).T
    t = np.asarray(node.get("translation", [0.0, 0.0, 0.0]), dtype=np.float64)
    r = _quat_matrix(node.get("rotation", [0.0, 0.0, 0.0, 1.0]))
    s = np.asarray(node.get("scale", [1.0, 1.0, 1.0]), dtype=np.float64)
    m = np.eye(4, dtype=np.float64)
    m[:3, :3] = r @ np.diag(s)
    m[:3, 3] = t
    return m


def _node_instances(doc: dict) -> list[tuple[str, int, np.ndarray]]:
    nodes = doc.get("nodes", [])
    scene_index = int(doc.get("scene", 0))
    scenes = doc.get("scenes", [])
    roots = scenes[scene_index].get("nodes", []) if scenes else list(range(len(nodes)))
    result: list[tuple[str, int, np.ndarray]] = []

    def walk(index: int, parent: np.ndarray, stack: tuple[int, ...]) -> None:
        require(index not in stack, "glTF node cycle")
        node = nodes[index]
        world = parent @ node_matrix(node)
        if "mesh" in node:
            result.append((node.get("name", f"node_{index}"), int(node["mesh"]), world))
        for child in node.get("children", []):
            walk(int(child), world, stack + (index,))

    for root in roots:
        walk(int(root), np.eye(4, dtype=np.float64), ())
    return result


@dataclass
class MeshPart:
    name: str
    material: int
    positions: np.ndarray  # (N,3), glTF world space
    triangles: np.ndarray  # (T,3), uint32 indices into positions
    normals: np.ndarray | None

    def transformed(self, matrix: np.ndarray) -> "MeshPart":
        p = self.positions @ matrix[:3, :3].T + matrix[:3, 3]
        n = None
        if self.normals is not None:
            n = self.normals @ matrix[:3, :3].T
            length = np.linalg.norm(n, axis=1, keepdims=True)
            n = n / np.maximum(length, 1e-12)
        return MeshPart(self.name, self.material, p, self.triangles, n)


def load_mesh_parts(path: Path) -> list[MeshPart]:
    doc, binary, _ = read_glb(path)
    result: list[MeshPart] = []
    for name, mesh_index, matrix in _node_instances(doc):
        mesh = doc["meshes"][mesh_index]
        for primitive_index, primitive in enumerate(mesh.get("primitives", [])):
            if primitive.get("mode", 4) != 4:
                continue
            attrs = primitive["attributes"]
            positions = accessor(doc, binary, attrs["POSITION"]).astype(np.float64)
            if "indices" in primitive:
                triangles = accessor(doc, binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
            else:
                require(len(positions) % 3 == 0, f"Non-indexed non-triangle mesh: {path}")
                triangles = np.arange(len(positions), dtype=np.int64).reshape(-1, 3)
            normals = None
            if "NORMAL" in attrs:
                normals = accessor(doc, binary, attrs["NORMAL"]).astype(np.float64)
            part = MeshPart(
                f"{name}:{mesh.get('name', mesh_index)}:{primitive_index}",
                int(primitive.get("material", -1)),
                positions,
                triangles.astype(np.int64),
                normals,
            ).transformed(matrix)
            result.append(part)
    require(result, f"No triangle meshes: {path}")
    return result


def combine_parts(parts: Iterable[MeshPart]) -> MeshPart:
    parts = list(parts)
    require(parts, "No mesh parts to combine")
    positions = []
    triangles = []
    normals = []
    offset = 0
    has_normals = all(p.normals is not None for p in parts)
    for part in parts:
        positions.append(part.positions)
        triangles.append(part.triangles + offset)
        if has_normals:
            normals.append(part.normals)
        offset += len(part.positions)
    return MeshPart(
        "combined",
        parts[0].material,
        np.concatenate(positions, axis=0),
        np.concatenate(triangles, axis=0),
        np.concatenate(normals, axis=0) if has_normals else None,
    )


def ue_from_gltf_m(points_m: np.ndarray) -> np.ndarray:
    """Map glTF Y-up metres to UE Z-up centimetres."""
    p = np.asarray(points_m, dtype=np.float64)
    return np.column_stack((100.0 * p[:, 0], 100.0 * p[:, 2], 100.0 * p[:, 1]))


def blender_from_ue_cm(points_cm: np.ndarray) -> np.ndarray:
    """Map UE left-handed centimetres to Blender right-handed metres."""
    p = np.asarray(points_cm, dtype=np.float64) / 100.0
    return np.column_stack((p[:, 0], -p[:, 1], p[:, 2]))


def rotate_ue_xy(points_cm: np.ndarray, yaw_deg: float) -> np.ndarray:
    a = math.radians(yaw_deg)
    c, s = math.cos(a), math.sin(a)
    out = np.array(points_cm, dtype=np.float64, copy=True)
    x = out[:, 0].copy()
    y = out[:, 1].copy()
    out[:, 0] = c * x - s * y
    out[:, 1] = s * x + c * y
    return out


@dataclass
class Terrain:
    points_m: np.ndarray
    heights_m: np.ndarray
    _sampler: LinearNDInterpolator

    @classmethod
    def from_scenery(cls, path: Path = SOURCE_SCENERY) -> "Terrain":
        doc, binary, _ = read_glb(path)
        # In the authored Scenery.glb the first 16 meshes are the Land tiles.
        parts: list[MeshPart] = []
        for name, mesh_index, matrix in _node_instances(doc):
            if mesh_index >= 16:
                continue
            for primitive in doc["meshes"][mesh_index]["primitives"]:
                attrs = primitive["attributes"]
                p = accessor(doc, binary, attrs["POSITION"]).astype(np.float64)
                if "indices" in primitive:
                    t = accessor(doc, binary, primitive["indices"]).astype(np.int64).reshape(-1, 3)
                else:
                    t = np.arange(len(p), dtype=np.int64).reshape(-1, 3)
                parts.append(MeshPart(name, -1, p, t, None).transformed(matrix))
        all_parts = [p for p in parts if len(p.positions)]
        require(len(all_parts) == 16, f"Expected 16 Land tiles, found {len(all_parts)}")
        positions = np.concatenate([p.positions for p in all_parts])
        # Land is a heightfield: each (x,z) has one height.  Quantize only to
        # weld split vertices at tile seams.
        unique: dict[tuple[int, int], float] = {}
        for x, y, z in positions:
            key = (round(float(x), 5), round(float(z), 5))
            if key not in unique or y > unique[key]:
                unique[key] = float(y)
        xz = np.asarray(list(unique.keys()), dtype=np.float64)
        heights = np.asarray(list(unique.values()), dtype=np.float64)
        return cls(xz, heights, LinearNDInterpolator(xz, heights, fill_value=np.nan))

    def height_m(self, x_m: np.ndarray | float, y_m: np.ndarray | float) -> np.ndarray:
        return self._sampler(x_m, y_m)

    def samples_on_ring(self, center_m: tuple[float, float], radius_m: float, count: int = 72) -> np.ndarray:
        angles = np.linspace(0.0, 2.0 * math.pi, count, endpoint=False)
        x = center_m[0] + radius_m * np.cos(angles)
        y = center_m[1] + radius_m * np.sin(angles)
        return np.asarray(self.height_m(x, y), dtype=np.float64)


def load_keep_placement(path: Path = KEEP_PLACEMENT) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def foundation_surface_samples(placement: dict, steps: int = 7) -> np.ndarray:
    """Dense samples on the visible old 84-triangle foundation, UE cm.

    The runtime foundation uses the keep bottom hull expanded 1.02 at its top
    and 1.16 at its bottom (the values recorded by fit_ridge_keep.py).
    """
    hull_m = np.asarray(placement["bottom_hull_gltf_xz_m"], dtype=np.float64)
    top_expand = float(placement["foundation_top_expand"])
    bottom_expand = float(placement["foundation_bottom_expand"])
    top_hull = hull_m * top_expand
    bottom_hull = hull_m * bottom_expand
    top_local_y = float(placement["foundation_local_top_y_m"])
    bottom_local_y = float(placement["foundation_local_bottom_y_m"])
    scale = float(placement["ue_scale"])
    yaw = float(placement["yaw_deg"])
    anchor = np.asarray(placement["ue_anchor_cm"], dtype=np.float64)
    keep_local_min_y = float(placement["ridge_keep_local_bounds_gltf_m"]["min"][1])

    def world(xz: np.ndarray, local_y: float) -> np.ndarray:
        p = np.column_stack(
            (
                xz[:, 0] * 100.0,
                xz[:, 1] * 100.0,
                np.full(len(xz), (local_y - keep_local_min_y) * 100.0),
            )
        )
        p = rotate_ue_xy(p, yaw) * scale
        p[:, 0] += anchor[0]
        p[:, 1] += anchor[1]
        p[:, 2] += anchor[2]
        return p

    samples = [world(top_hull, top_local_y), world(bottom_hull, bottom_local_y)]
    center_top = world(np.zeros((1, 2)), top_local_y)
    center_bottom = world(np.zeros((1, 2)), bottom_local_y)
    samples.extend([center_top, center_bottom])
    # Side bands plus a few interior rows give a stable projected silhouette
    # without needing a full triangle rasteriser.
    n = len(hull_m)
    for band in range(steps):
        t = band / max(1, steps - 1)
        hull = top_hull * (1.0 - t) + bottom_hull * t
        y = top_local_y * (1.0 - t) + bottom_local_y * t
        for i in range(n):
            a = hull[i]
            b = hull[(i + 1) % n]
            for s in range(steps):
                q = a + (b - a) * (s / max(1, steps))
                samples.append(world(q[None, :], y))
    return np.concatenate(samples, axis=0)


def keep_bottom_hull_world(placement: dict) -> np.ndarray:
    hull = np.asarray(placement["bottom_hull_gltf_xz_m"], dtype=np.float64)
    local_y = float(placement["ridge_keep_local_bounds_gltf_m"]["min"][1])
    p = np.column_stack(
        (
            hull[:, 0] * 100.0,
            hull[:, 1] * 100.0,
            np.zeros(len(hull)),
        )
    )
    p = rotate_ue_xy(p, float(placement["yaw_deg"]))
    p *= float(placement["ue_scale"])
    anchor = np.asarray(placement["ue_anchor_cm"], dtype=np.float64)
    p[:, 0] += anchor[0]
    p[:, 1] += anchor[1]
    p[:, 2] += anchor[2]
    return p


@dataclass
class Camera:
    name: str
    eye_cm: np.ndarray
    look_cm: np.ndarray
    hfov_deg: float
    width: int = 640
    height: int = 360

    def __post_init__(self) -> None:
        self.eye_cm = np.asarray(self.eye_cm, dtype=np.float64)
        self.look_cm = np.asarray(self.look_cm, dtype=np.float64)
        forward = self.look_cm - self.eye_cm
        length = np.linalg.norm(forward)
        require(length > 1e-9, f"Bad camera {self.name}")
        self.forward = forward / length
        world_up = np.asarray([0.0, 0.0, 1.0])
        right = np.cross(world_up, self.forward)
        if np.linalg.norm(right) < 1e-9:
            right = np.asarray([1.0, 0.0, 0.0])
        self.right = right / np.linalg.norm(right)
        self.up = np.cross(self.forward, self.right)
        self.up /= np.linalg.norm(self.up)
        self.focal = 0.5 * self.width / math.tan(math.radians(self.hfov_deg) * 0.5)

    def project(self, points_cm: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
        d = np.asarray(points_cm, dtype=np.float64) - self.eye_cm
        depth = d @ self.forward
        safe = np.maximum(depth, 1e-6)
        sx = 0.5 * self.width + self.focal * (d @ self.right) / safe
        sy = 0.5 * self.height - self.focal * (d @ self.up) / safe
        valid = (depth > 1.0) & (sx >= 0.0) & (sx < self.width) & (sy >= 0.0) & (sy < self.height)
        return np.column_stack((sx, sy)), depth, valid

    def project_to_pixels(self, points_cm: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
        uv, depth, valid = self.project(points_cm)
        px = np.clip(np.rint(uv[:, 0]).astype(np.int64), 0, self.width - 1)
        py = np.clip(np.rint(uv[:, 1]).astype(np.int64), 0, self.height - 1)
        return np.column_stack((px, py)), depth, valid


def depth_splat(
    cam: Camera,
    points_cm: np.ndarray,
    dilate_px: int = 2,
) -> tuple[np.ndarray, np.ndarray]:
    """Nearest-depth point splat. Returns (depth, coverage mask)."""
    pixels, depth, valid = cam.project_to_pixels(points_cm)
    pixels = pixels[valid]
    depth = depth[valid]
    flat = pixels[:, 1] * cam.width + pixels[:, 0]
    out = np.full(cam.width * cam.height, np.inf, dtype=np.float64)
    np.minimum.at(out, flat, depth)
    depth_map = out.reshape(cam.height, cam.width)
    mask = np.isfinite(depth_map)
    if dilate_px > 0:
        # Dilation affects coverage only; do not invent nearer depths.
        mask = binary_dilation(mask, iterations=dilate_px)
    return depth_map, mask


def surface_samples_from_triangles(
    positions_cm: np.ndarray,
    triangles: np.ndarray,
    samples_per_triangle: int = 4,
) -> np.ndarray:
    """Jitter-free barycentric samples, enough for projection coverage checks."""
    tris = np.asarray(triangles, dtype=np.int64)
    if samples_per_triangle <= 1:
        return np.asarray(positions_cm, dtype=np.float64)
    weights = []
    for i in range(samples_per_triangle):
        for j in range(samples_per_triangle - i):
            weights.append(((i + 1 / 3) / samples_per_triangle, (j + 1 / 3) / samples_per_triangle))
    weights = np.asarray(weights, dtype=np.float64)
    weights = np.column_stack((weights[:, 0], weights[:, 1], 1.0 - weights[:, 0] - weights[:, 1]))
    a = positions_cm[tris[:, 0]]
    b = positions_cm[tris[:, 1]]
    c = positions_cm[tris[:, 2]]
    out = (
        a[:, None, :] * weights[None, :, 0, None]
        + b[:, None, :] * weights[None, :, 1, None]
        + c[:, None, :] * weights[None, :, 2, None]
    )
    return out.reshape(-1, 3)


def write_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
