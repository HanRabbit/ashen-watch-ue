#!/usr/bin/env python3
"""Deterministically turn the Web yard export into Unreal-ready source art.

Outputs, beside SourceArt/ash-yard/ash_yard_meshes.json:
  AshYardDetails.glb       four source meshes (mud, grate, curb, bed)
  footprint_mask.png       RGBA decal mask, 512 x 512
  footprint_normal.png     tangent-space normal derived from the same mask
  mud_coverage.png          RGBA UE control texture, 512 x 704
  contact_mask.png         diagnostic view of the exact CPU IsMud survey

No third-party Python package is required.
"""
from __future__ import annotations

import argparse
import json
import math
import struct
import zlib
from pathlib import Path

import numpy as np


def png_write(path: Path, rgba: np.ndarray) -> None:
    image = np.ascontiguousarray(rgba.astype(np.uint8, copy=False))
    if image.ndim != 3 or image.shape[2] not in (1, 3, 4):
        raise ValueError(f"PNG needs HxWx[1,3,4], got {image.shape}")
    height, width, channels = image.shape
    color_type = {1: 0, 3: 2, 4: 6}[channels]
    if channels in (3, 4):
        raw = image.tobytes()
    else:
        raw = image[:, :, 0].tobytes()
    stride = width * channels
    scan = b"".join(b"\x00" + raw[y * stride:(y + 1) * stride] for y in range(height))

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(scan, 9))
        + chunk(b"IEND", b"")
    )


def build_glb(payload: dict, output: Path) -> None:
    logical = [
        ("SM_AshYardMud", payload["mud"], payload.get("colors")),
        ("SM_AshYardDrainIron", payload["drain"]["AshYardDrainIron"], None),
        ("SM_AshYardDrainStone", payload["drain"]["AshYardDrainStone"], None),
        ("SM_AshYardDrainBed", payload["drain"]["AshYardDrainBed"], None),
    ]

    binary = bytearray()
    buffer_views: list[dict] = []
    accessors: list[dict] = []
    meshes: list[dict] = []
    nodes: list[dict] = []

    def append_view(data: bytes, target: int) -> int:
        while len(binary) % 4:
            binary.append(0)
        offset = len(binary)
        binary.extend(data)
        buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data), "target": target})
        return len(buffer_views) - 1

    def append_accessor(view: int, component: int, count: int, kind: str, minimum=None, maximum=None) -> int:
        item = {"bufferView": view, "componentType": component, "count": count, "type": kind}
        if minimum is not None:
            item["min"] = minimum
            item["max"] = maximum
        accessors.append(item)
        return len(accessors) - 1

    for mesh_index, (name, data, colors) in enumerate(logical):
        vertices = np.asarray([[p["x"], p["y"], p["z"]] for p in data["vertices"]], dtype=np.float32)
        normals = np.asarray(data["normals"], dtype=np.float32)
        indices = np.asarray(data["indices"], dtype=np.uint32)
        if vertices.shape != normals.shape or vertices.ndim != 2 or vertices.shape[1] != 3:
            raise ValueError(f"{name}: bad positions/normals")
        if colors is not None:
            rgba = np.asarray(colors, dtype=np.float32)
            if rgba.shape != (len(vertices), 4):
                raise ValueError(f"{name}: bad colours {rgba.shape}")

        pos_view = append_view(vertices.tobytes(), 34962)
        nrm_view = append_view(normals.tobytes(), 34962)
        idx_view = append_view(indices.tobytes(), 34963)
        attrs = {
            "POSITION": append_accessor(
                pos_view, 5126, len(vertices), "VEC3",
                vertices.min(axis=0).tolist(), vertices.max(axis=0).tolist()),
            "NORMAL": append_accessor(nrm_view, 5126, len(normals), "VEC3"),
        }
        if colors is not None:
            color_view = append_view(rgba.tobytes(), 34962)
            attrs["COLOR_0"] = append_accessor(color_view, 5126, len(rgba), "VEC4")
        index_accessor = append_accessor(idx_view, 5125, len(indices), "SCALAR")
        meshes.append({"name": name, "primitives": [{"attributes": attrs, "indices": index_accessor, "mode": 4}]})
        nodes.append({"name": name, "mesh": mesh_index})

    # The position accessor min/max must survive the helper's generic creation.
    for mesh, (_, data, _) in zip(meshes, logical):
        pos_accessor = accessors[mesh["primitives"][0]["attributes"]["POSITION"]]
        vertices = np.asarray([[p["x"], p["y"], p["z"]] for p in data["vertices"]], dtype=np.float32)
        pos_accessor["min"] = vertices.min(axis=0).tolist()
        pos_accessor["max"] = vertices.max(axis=0).tolist()

    while len(binary) % 4:
        binary.append(0)
    gltf = {
        "asset": {"version": "2.0", "generator": "Ashen Watch AshYard source exporter"},
        "scene": 0,
        "scenes": [{"nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "buffers": [{"byteLength": len(binary)}],
        "bufferViews": buffer_views,
        "accessors": accessors,
    }
    json_chunk = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    json_chunk += b" " * ((4 - len(json_chunk) % 4) % 4)
    total = 12 + 8 + len(json_chunk) + 8 + len(binary)
    output.write_bytes(
        struct.pack("<III", 0x46546C67, 2, total)
        + struct.pack("<II", len(json_chunk), 0x4E4F534A) + json_chunk
        + struct.pack("<II", len(binary), 0x004E4942) + bytes(binary)
    )


def generate_footprint(size: int = 512) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    # A boot read needs three masses: broad toe/ball, a narrow waist and a
    # smaller heel. The union is deliberately asymmetric so mirrored feet do
    # not look like two copies of the same rubber stamp.
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    u = (x + 0.5) / size * 2.0 - 1.0
    v = (y + 0.5) / size * 2.0 - 1.0

    def rounded_box(cx: float, cy: float, half_w: float, half_h: float, radius: float) -> np.ndarray:
        qx = np.maximum(np.abs(u - cx) - (half_w - radius), 0.0)
        qy = np.maximum(np.abs(v - cy) - (half_h - radius), 0.0)
        outside = np.sqrt(qx * qx + qy * qy) - radius
        return np.clip(0.5 - outside / 0.018, 0.0, 1.0)

    toe = rounded_box(0.012, 0.275, 0.245, 0.205, 0.090)
    ball = rounded_box(0.018, 0.090, 0.235, 0.165, 0.078)
    waist = rounded_box(0.040, -0.105, 0.125, 0.145, 0.050)
    heel = rounded_box(-0.018, -0.305, 0.170, 0.150, 0.068)
    sole = np.maximum(np.maximum(toe, ball), np.maximum(waist, heel))
    # A shallow cut along the inside edge of the arch, characteristic of a worn
    # sole without reducing the tread footprint to a decorative icon.
    arch_cut = rounded_box(-0.188, -0.035, 0.075, 0.155, 0.060)
    sole *= 1.0 - 0.72 * arch_cut
    sole = np.clip((sole - 0.42) / 0.58, 0.0, 1.0)

    tread = np.ones_like(u)
    for cy, half_h in ((0.390, 0.030), (0.305, 0.029), (0.220, 0.028), (0.135, 0.027),
                       (0.050, 0.025), (-0.255, 0.030), (-0.345, 0.028)):
        groove = (np.abs(v - cy) < half_h).astype(np.float32)
        tread *= 1.0 - 0.40 * groove
    for cx in (-0.095, -0.015, 0.070):
        tread *= 1.0 - 0.13 * ((np.abs(u - cx) < 0.009) & (v > 0.03)).astype(np.float32)
    for cx in (-0.055, 0.045):
        tread *= 1.0 - 0.10 * ((np.abs(u - cx) < 0.009) & (v < -0.22)).astype(np.float32)

    ragged = 0.035 * np.sin(u * 31.0 + v * 19.0) + 0.020 * np.cos(v * 43.0 - u * 15.0)
    alpha = np.clip(sole * (1.0 + ragged) * tread, 0.0, 1.0)
    height = alpha * (0.57 + 0.25 * (1.0 - tread) + 0.028 * np.sin(u * 37.0) * np.sin(v * 31.0))
    height = np.clip(height, 0.0, 1.0)

    mask = np.zeros((size, size, 4), dtype=np.uint8)
    mask[..., 0] = np.clip(88 + 58 * height, 0, 255).astype(np.uint8)
    mask[..., 1] = np.clip(74 + 48 * height, 0, 255).astype(np.uint8)
    mask[..., 2] = np.clip(60 + 39 * height, 0, 255).astype(np.uint8)
    mask[..., 3] = np.clip(alpha * 245.0, 0, 255).astype(np.uint8)

    gy, gx = np.gradient(height)
    normal = np.dstack((-gx * 5.2, -gy * 5.2, np.ones_like(height)))
    normal /= np.maximum(np.linalg.norm(normal, axis=2, keepdims=True), 1e-6)
    normal_rgb = np.zeros((size, size, 4), dtype=np.uint8)
    normal_rgb[..., :3] = np.clip((normal * 0.5 + 0.5) * 255.0, 0, 255).astype(np.uint8)
    normal_rgb[..., 3] = 255
    return mask, normal_rgb, height


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", default=str(Path(__file__).resolve().parents[1] / "ash-yard"))
    args = parser.parse_args()
    source = Path(args.dir).resolve()
    source.mkdir(parents=True, exist_ok=True)
    payload = json.loads((source / "ash_yard_meshes.json").read_text())

    build_glb(payload, source / "AshYardDetails.glb")
    mask, normal, _ = generate_footprint()
    png_write(source / "footprint_mask.png", mask)
    png_write(source / "footprint_normal.png", normal)

    coverage_meta = payload["stats"]["mudCoverageTexture"]
    coverage_width, coverage_height = coverage_meta["width"], coverage_meta["height"]
    coverage_raw = np.fromfile(source / coverage_meta["file"], dtype=np.uint8)
    expected = coverage_width * coverage_height * 4
    if coverage_raw.size != expected:
        raise ValueError(f'mud coverage needs {expected} RGBA bytes, got {coverage_raw.size}')
    png_write(source / 'mud_coverage.png', coverage_raw.reshape(coverage_height, coverage_width, 4))
    (source / coverage_meta['file']).unlink()

    meta = json.loads((source / "contact_mask.json").read_text())
    bits = np.fromfile(source / "contact_mask.bin", dtype=np.uint8)
    width, height = meta["width"], meta["height"]
    packed = np.unpackbits(bits, bitorder="little")[:width * height].reshape(height, width)
    gray = np.repeat((packed * 255).astype(np.uint8)[:, :, None], 3, axis=2)
    png_write(source / "contact_mask.png", gray)

    print(
        "ASH_YARD_SOURCE_OK",
        f"glb={source / 'AshYardDetails.glb'}",
        f"mask={width}x{height}",
        f"footprint=512x512",
        f"coverage={coverage_width}x{coverage_height}",
    )


if __name__ == "__main__":
    main()
