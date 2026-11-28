#!/usr/bin/env python3
"""Generate irregular distant-spruce prototypes as GLB without Blender or UE.

The Web source fir is a narrow leader with overlapping branch fans rather than
a smooth cone.  These prototypes keep that language and add silhouette
complexity where the UE screenshot was coarse:

  * discrete branch fans with real gaps between whorls;
  * asymmetric reach, droop and angular spacing;
  * jagged outer tips and folded upper/lower faces;
  * a forked top instead of a single Christmas-tree triangle.

Coordinates are metres in glTF Y-up space and are scaled to centimetres by the
Unreal glTF importer.  Bounds/pivot match the original fir prototypes: x/z
centred at 0, root at y=-0.10, top at y=1.0.  The near prototype deliberately
extends the 96-triangle Web crown; the far LOD is still broken-edged but
cheaper than the near mesh.  Instance transforms and RGB are not baked here.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from functools import cache
import json
import math
from pathlib import Path
import struct
from typing import Iterable

Vec3 = tuple[float, float, float]
Color = tuple[float, float, float]


def _srgb_to_linear(channel: int) -> float:
    value = channel / 255.0
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def _linear_hex(value: int) -> Color:
    return (_srgb_to_linear((value >> 16) & 255),
            _srgb_to_linear((value >> 8) & 255),
            _srgb_to_linear(value & 255))


# Authored palette converted once at generation time.  Scene-light colours are
# already linear and are never gamma-converted by this generator or materials.
DARK_GREEN = _linear_hex(0x202E28)
LIT_GREEN = _linear_hex(0x566355)
TRUNK = _linear_hex(0x181B16)


def _normalize(v: Vec3) -> Vec3:
    length = math.sqrt(sum(c * c for c in v)) or 1.0
    return (v[0] / length, v[1] / length, v[2] / length)


LIGHT_DIR = _normalize((0.32, 0.75, 0.58))


def _sub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _cross(a: Vec3, b: Vec3) -> Vec3:
    return (a[1] * b[2] - a[2] * b[1],
            a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def _dot(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _mix(a: Color, b: Color, t: float) -> Color:
    return (a[0] + (b[0] - a[0]) * t,
            a[1] + (b[1] - a[1]) * t,
            a[2] + (b[2] - a[2]) * t)


def _fract(value: float) -> float:
    return value - math.floor(value)


def _noise(index: int, salt: int) -> float:
    # Deterministic, non-periodic-looking 0..1 scalar for per-branch variation.
    return _fract(math.sin(index * 12.9898 + salt * 78.233) * 43758.5453)


@dataclass(frozen=True)
class FirSpec:
    whorls: int
    branches: int
    loop_points: int
    segments: int
    vertical_ribbon: bool
    forked_tip: bool
    top_sprays: int
    trunk_sides: int
    phase: float
    seed: int
    missing_branches: tuple[int, ...]


SPECS: dict[str, FirSpec] = {
    "SM_AshDistantFirNear": FirSpec(
        whorls=8,
        branches=4,
        loop_points=5,
        segments=4,
        vertical_ribbon=True,
        forked_tip=True,
        top_sprays=3,
        trunk_sides=5,
        phase=0.17,
        seed=11,
        missing_branches=(1, 3, 5, 7),
    ),
    "SM_AshDistantFirFar": FirSpec(
        whorls=5,
        branches=2,
        loop_points=3,
        segments=1,
        vertical_ribbon=False,
        forked_tip=False,
        top_sprays=0,
        trunk_sides=3,
        phase=0.41,
        seed=29,
        missing_branches=(1, 3),
    ),
}


class MeshBuilder:
    def __init__(self) -> None:
        self.positions: list[float] = []
        self.normals: list[float] = []
        self.colors: list[float] = []
        self.indices: list[int] = []
        self.triangles = 0
        self.branches = 0

    def triangle(
        self,
        a: Vec3,
        b: Vec3,
        c: Vec3,
        *,
        reference_normal: Vec3,
        shade: float,
        color = DARK_GREEN,
        lit = LIT_GREEN,
    ) -> None:
        normal = _cross(_sub(b, a), _sub(c, a))
        if _dot(normal, reference_normal) < 0.0:
            b, c = c, b
            normal = (-normal[0], -normal[1], -normal[2])
        normal = _normalize(normal)
        center_y = (a[1] + b[1] + c[1]) / 3.0
        exposure = max(0.0, min(1.0, shade + 0.22 * (center_y + 0.1)))
        color = _mix(color, lit, exposure)

        base = len(self.positions) // 3
        for point in (a, b, c):
            self.positions.extend(point)
            self.normals.extend(normal)
            self.colors.extend(color)
        self.indices.extend((base, base + 1, base + 2))
        self.triangles += 1

    def bounds(self) -> tuple[Vec3, Vec3]:
        xs = self.positions[0::3]
        ys = self.positions[1::3]
        zs = self.positions[2::3]
        return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


def _branch_cluster(
    mesh: MeshBuilder,
    *,
    angle: float,
    height: float,
    reach: float,
    spread: float,
    droop: float,
    loop_points: int,
    segments: int,
    vertical_ribbon: bool,
    forked_tip: bool,
    shade: float,
) -> None:
    """A drooping branch spine with crossed needle ribbons and a forked tip."""
    ux, uz = math.cos(angle), math.sin(angle)
    tx, tz = -uz, ux
    phase = angle * 1.7 + height * 11.0

    def point(radius: float, y: float, tangent: float) -> Vec3:
        return (ux * radius + tx * tangent, y, uz * radius + tz * tangent)

    spine: list[tuple[float, float, float]] = []
    for index in range(segments + 1):
        t = index / segments
        radius = 0.018 + (reach - 0.018) * t
        y = height - droop * (t ** 1.55)
        y += (0.010 + spread * 0.08) * math.sin(phase + index * 1.31) * t
        tangent = spread * 0.10 * math.sin(phase * 0.7 + index * 1.9)
        spine.append((radius, y, tangent))

    # Horizontal ribbon: a thin, tapered branch seen from front/side.
    for index in range(segments):
        r0, y0, t0 = spine[index]
        r1, y1, t1 = spine[index + 1]
        w0 = spread * (1.0 - 0.62 * index / segments)
        w1 = spread * (1.0 - 0.62 * (index + 1) / segments)
        a_l = point(r0, y0, t0 + w0)
        a_r = point(r0, y0, t0 - w0)
        b_l = point(r1, y1, t1 + w1)
        b_r = point(r1, y1, t1 - w1)
        mesh.triangle(a_l, b_l, a_r, reference_normal=(0.0, 1.0, 0.0),
                      shade=shade + 0.10)
        mesh.triangle(a_r, b_l, b_r, reference_normal=(0.0, 1.0, 0.0),
                      shade=shade + 0.05)

    # Vertical ribbon: gives the same branch volume when viewed edge-on.  The
    # far LOD omits it and keeps only two spine segments.
    for index in range(segments if vertical_ribbon else 0):
        r0, y0, t0 = spine[index]
        r1, y1, t1 = spine[index + 1]
        h0 = spread * 0.34 * (1.0 - 0.45 * index / segments)
        h1 = spread * 0.34 * (1.0 - 0.45 * (index + 1) / segments)
        a_t = point(r0, y0 + h0, t0)
        a_b = point(r0, y0 - h0, t0)
        b_t = point(r1, y1 + h1, t1)
        b_b = point(r1, y1 - h1, t1)
        ref = _normalize((ux, 0.0, uz))
        mesh.triangle(a_t, b_t, a_b, reference_normal=ref, shade=shade + 0.15)
        mesh.triangle(a_b, b_t, b_b, reference_normal=ref, shade=max(0.02, shade - 0.10))

    # Alternating needle tips break the spine into a saw-toothed, drooping
    # branch silhouette instead of a smooth triangular tier.
    for index in range(1, segments + 1):
        radius, y, tangent = spine[index]
        sign = -1.0 if index % 2 else 1.0
        near_radius, near_y, near_tangent = spine[max(0, index - 1)]
        tip_radius = radius + (reach - radius) * 0.20
        tip = point(
            tip_radius,
            y - droop * (0.16 + 0.12 * (index % 3)),
            tangent + sign * spread * (0.72 + 0.22 * (index % 2)),
        )
        root = point(near_radius, near_y, near_tangent)
        shoulder = point(radius, y + spread * 0.20, tangent)
        mesh.triangle(root, shoulder, tip, reference_normal=(0.0, 1.0, 0.0),
                      shade=shade + 0.18)

    # Fork the outer tip into two unequal points on the near/mid prototype.
    # The far LOD keeps the broken spine only.
    if forked_tip:
        r_end, y_end, t_end = spine[-1]
        fork_a = point(reach * 1.015, y_end - droop * 0.14, t_end + spread * 0.28)
        fork_b = point(reach * 0.945, y_end - droop * 0.31, t_end - spread * 0.34)
        root = point(r_end * 0.78, y_end + droop * 0.10, t_end)
        mesh.triangle(root, fork_a, fork_b, reference_normal=(0.0, 1.0, 0.0),
                      shade=shade + 0.24)
    mesh.branches += 1

@cache
def _authored_crowns():
    """Preserve the solid green leader and shaded fans, not just a bare trunk.

    Individual needle ribbons disappear below a pixel on the far ridge. The Web
    hull supplies their integrated colour/coverage at every viewing angle.
    Source export uses float3 attributes and local uint16 triangle indices.
    """
    source = Path(__file__).resolve().parents[2] / 'SourceArt/three/scenery/Scenery.glb'
    data = source.read_bytes()
    size, = struct.unpack_from('<I', data, 12)
    doc = json.loads(data[20:20+size]); blob = memoryview(data)[28+size:]
    def read(attr):
        acc = doc['accessors'][attr]; view = doc['bufferViews'][acc['bufferView']]
        fmt = {(5126, 'VEC3'): '<3f', (5123, 'SCALAR'): '<H'}[acc['componentType'], acc['type']]
        offset = view.get('byteOffset', 0) + acc.get('byteOffset', 0)
        stride = view.get('byteStride', struct.calcsize(fmt))
        return [v for i in range(acc['count']) for v in struct.unpack_from(fmt, blob, offset+i*stride)]
    result = {}
    for n in doc['nodes']:
        if n.get('name') not in ('SM_FirNear', 'SM_FirFar'): continue
        prim = doc['meshes'][n['mesh']]['primitives'][0]
        result[n['name']] = [read(prim['attributes'][k]) for k in ('POSITION','NORMAL','COLOR_0')] + [read(prim['indices'])]
    return result


def _build_fir(spec: FirSpec) -> MeshBuilder:
    mesh = MeshBuilder()
    key = 'SM_FirNear' if spec.vertical_ribbon else 'SM_FirFar'
    pos, norms, colors, indices = _authored_crowns()[key]
    mesh.positions.extend(pos); mesh.normals.extend(norms)
    mesh.colors.extend(colors); mesh.indices.extend(indices)
    mesh.triangles = len(indices) // 3

    for whorl in range(spec.whorls):
        t = whorl / max(1, spec.whorls - 1)
        height = 0.17 + 0.68 * t + (_noise(whorl, spec.seed) - 0.5) * 0.055
        count = spec.branches - (1 if whorl in spec.missing_branches else 0)
        count = max(1, count)
        base_angle = spec.phase + whorl * 2.399963 + (_noise(whorl, spec.seed + 3) - 0.5) * 0.35
        base_reach = (0.205 - 0.100 * t) * (0.90 if count < spec.branches else 1.0)

        for branch in range(count):
            noise = _noise(whorl * 17 + branch, spec.seed + 7)
            angle = base_angle + branch * (2.0 * math.pi / count) + (noise - 0.5) * 0.48
            reach = base_reach * (0.78 + 0.42 * _noise(whorl * 13 + branch, spec.seed + 11))
            spread = (0.052 + 0.038 * _noise(whorl * 7 + branch, spec.seed + 17)) * (1.0 - 0.20 * t)
            droop = 0.035 + 0.070 * _noise(whorl * 19 + branch, spec.seed + 23)
            branch_height = height + (_noise(whorl * 23 + branch, spec.seed + 31) - 0.5) * 0.075
            shade = 0.16 + 0.42 * t + 0.10 * noise
            _branch_cluster(
                mesh,
                angle=angle,
                height=branch_height,
                reach=reach,
                spread=spread,
                droop=droop,
                loop_points=spec.loop_points,
                segments=spec.segments,
                vertical_ribbon=spec.vertical_ribbon,
                forked_tip=spec.forked_tip,
                shade=shade,
            )

    # Small top sprays provide separate pointed tips and visible gaps.  The
    # far LOD omits them to keep the far LOD below 70 triangles.
    top_sprays = (
        (spec.phase + 0.10, 0.820, 0.112, 0.038, 0.050),
        (spec.phase + 2.30, 0.870, 0.090, 0.031, 0.046),
        (spec.phase + 4.40, 0.915, 0.060, 0.022, 0.038),
    )
    for index, (angle, height, reach, spread, droop) in enumerate(top_sprays[:spec.top_sprays]):
        _branch_cluster(
            mesh,
            angle=angle,
            height=min(height, 0.925),
            reach=reach,
            spread=spread,
            droop=droop,
            loop_points=spec.loop_points,
            segments=spec.segments,
            vertical_ribbon=spec.vertical_ribbon,
            forked_tip=spec.forked_tip,
            shade=0.58 + index * 0.04,
        )

    return mesh


def build_prototypes() -> dict[str, MeshBuilder]:
    return {name: _build_fir(spec) for name, spec in SPECS.items()}


def prototype_stats() -> dict[str, dict[str, object]]:
    result: dict[str, dict[str, object]] = {}
    for name, mesh in build_prototypes().items():
        low, high = mesh.bounds()
        spec = SPECS[name]
        result[name] = {
            "triangles": mesh.triangles,
            "vertices": len(mesh.positions) // 3,
            "branches": mesh.branches,
            "whorls": spec.whorls,
            "loop_points": spec.loop_points,
            "segments": spec.segments,
            "vertical_ribbon": spec.vertical_ribbon,
            "forked_tip": spec.forked_tip,
            "top_sprays": spec.top_sprays,
            "bounds": [list(low), list(high)],
        }
    return result


def _pad4(data: bytearray) -> None:
    while len(data) % 4:
        data.append(0)


def _append_view(blob: bytearray, views: list[dict], data: bytes, target: int | None) -> int:
    _pad4(blob)
    offset = len(blob)
    blob.extend(data)
    view = {"buffer": 0, "byteOffset": offset, "byteLength": len(data)}
    if target is not None:
        view["target"] = target
    views.append(view)
    return len(views) - 1


def _float_bytes(values: Iterable[float]) -> bytes:
    values = tuple(values)
    return struct.pack("<" + "f" * len(values), *values)


def write_glb(output: Path) -> Path:
    builders = build_prototypes()
    blob = bytearray()
    views: list[dict] = []
    accessors: list[dict] = []
    meshes: list[dict] = []
    nodes: list[dict] = []

    for mesh_index, (name, mesh) in enumerate(builders.items()):
        low, high = mesh.bounds()

        pos_view = _append_view(blob, views, _float_bytes(mesh.positions), 34962)
        pos_accessor = len(accessors)
        accessors.append({
            "bufferView": pos_view,
            "componentType": 5126,
            "count": len(mesh.positions) // 3,
            "type": "VEC3",
            "min": list(low),
            "max": list(high),
        })

        normal_view = _append_view(blob, views, _float_bytes(mesh.normals), 34962)
        normal_accessor = len(accessors)
        accessors.append({
            "bufferView": normal_view,
            "componentType": 5126,
            "count": len(mesh.normals) // 3,
            "type": "VEC3",
        })

        color_view = _append_view(blob, views, _float_bytes(mesh.colors), 34962)
        color_accessor = len(accessors)
        accessors.append({
            "bufferView": color_view,
            "componentType": 5126,
            "count": len(mesh.colors) // 3,
            "type": "VEC3",
        })

        index_component = 5123 if len(mesh.positions) // 3 < 65536 else 5125
        index_format = "H" if index_component == 5123 else "I"
        index_data = struct.pack("<" + index_format * len(mesh.indices), *mesh.indices)
        index_view = _append_view(blob, views, index_data, 34963)
        index_accessor = len(accessors)
        accessors.append({
            "bufferView": index_view,
            "componentType": index_component,
            "count": len(mesh.indices),
            "type": "SCALAR",
        })

        meshes.append({
            "name": name,
            "primitives": [{
                "attributes": {
                    "POSITION": pos_accessor,
                    "NORMAL": normal_accessor,
                    "COLOR_0": color_accessor,
                },
                "indices": index_accessor,
                "mode": 4,
            }],
        })
        nodes.append({"name": name, "mesh": mesh_index})

    _pad4(blob)
    gltf = {
        "asset": {"version": "2.0", "generator": "ash-distant-scenery-spruce-fans"},
        "scene": 0,
        "scenes": [{"name": "AshDistantScenery", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": views,
        "accessors": accessors,
    }
    json_chunk = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(json_chunk) % 4:
        json_chunk += b" "
    total_length = 12 + 8 + len(json_chunk) + 8 + len(blob)
    glb = bytearray(struct.pack("<4sII", b"glTF", 2, total_length))
    glb.extend(struct.pack("<I4s", len(json_chunk), b"JSON"))
    glb.extend(json_chunk)
    glb.extend(struct.pack("<I4s", len(blob), b"BIN\x00"))
    glb.extend(blob)

    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(glb)
    return output


def default_output() -> Path:
    return Path(__file__).resolve().parents[2] / "SourceArt" / "three" / "distant_scenery" / "DistantFirs.glb"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=default_output())
    parser.add_argument("--stats", action="store_true", help="Print prototype metrics without writing files")
    args = parser.parse_args()
    if args.stats:
        print(json.dumps(prototype_stats(), indent=2))
        return
    print(write_glb(args.output))


if __name__ == "__main__":
    main()
