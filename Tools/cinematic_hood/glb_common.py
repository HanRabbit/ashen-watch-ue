"""Small, dependency-free GLB reader/writer used by the hood build tools.

Only standard glTF 2.0 accessors used by the two source assets are supported.
The helpers deliberately preserve embedded image bytes and untouched JSON.
"""
from __future__ import annotations

import json
import struct
from pathlib import Path
from typing import Any

JSON_CHUNK = 0x4E4F534A
BIN_CHUNK = 0x004E4942

COMPONENT_FORMATS = {
    5120: "b",
    5121: "B",
    5122: "h",
    5123: "H",
    5125: "I",
    5126: "f",
}
TYPE_COMPONENTS = {
    "SCALAR": 1,
    "VEC2": 2,
    "VEC3": 3,
    "VEC4": 4,
    "MAT2": 4,
    "MAT3": 9,
    "MAT4": 16,
}


def align4(value: int) -> int:
    return (value + 3) & ~3


def read_glb(path: str | Path) -> tuple[dict[str, Any], bytes]:
    data = Path(path).read_bytes()
    if len(data) < 20:
        raise ValueError(f"Not a GLB: {path}")
    magic, version, total = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2 or total != len(data):
        raise ValueError(f"Unsupported GLB header: {path}")
    doc = None
    binary = b""
    offset = 12
    while offset < total:
        length, kind = struct.unpack_from("<II", data, offset)
        chunk = data[offset + 8 : offset + 8 + length]
        offset += 8 + length
        if kind == JSON_CHUNK:
            doc = json.loads(chunk.decode("utf-8").rstrip(" \t\r\n\x00"))
        elif kind == BIN_CHUNK:
            binary = chunk
    if doc is None:
        raise ValueError(f"GLB has no JSON chunk: {path}")
    return doc, binary


def write_glb(path: str | Path, doc: dict[str, Any], binary: bytes) -> None:
    encoded = json.dumps(doc, separators=(",", ":"), ensure_ascii=False).encode("utf-8")
    encoded += b" " * (align4(len(encoded)) - len(encoded))
    binary += b"\x00" * (align4(len(binary)) - len(binary))
    total = 12 + 8 + len(encoded) + (8 + len(binary) if binary else 0)
    out = bytearray()
    out.extend(struct.pack("<III", 0x46546C67, 2, total))
    out.extend(struct.pack("<II", len(encoded), JSON_CHUNK))
    out.extend(encoded)
    if binary:
        out.extend(struct.pack("<II", len(binary), BIN_CHUNK))
        out.extend(binary)
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_bytes(bytes(out))


def accessor_view(doc: dict[str, Any], binary: bytes, accessor_index: int) -> tuple[list[Any], dict[str, Any]]:
    accessor = doc["accessors"][accessor_index]
    view = doc["bufferViews"][accessor["bufferView"]]
    component_type = accessor["componentType"]
    component_format = COMPONENT_FORMATS[component_type]
    components = TYPE_COMPONENTS[accessor["type"]]
    item_size = struct.calcsize("<" + component_format * components)
    stride = view.get("byteStride", item_size)
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    values = []
    for index in range(accessor["count"]):
        raw = struct.unpack_from("<" + component_format * components, binary, start + index * stride)
        values.append(raw[0] if components == 1 else raw)
    return values, accessor


def pack_accessor(values: list[Any], component_type: int, type_name: str) -> bytes:
    components = TYPE_COMPONENTS[type_name]
    component_format = COMPONENT_FORMATS[component_type]
    out = bytearray()
    for value in values:
        if components == 1:
            out.extend(struct.pack("<" + component_format, value))
        else:
            out.extend(struct.pack("<" + component_format * components, *value))
    return bytes(out)


def append_buffer_view(doc: dict[str, Any], binary: bytearray, payload: bytes, *, target: int | None = None) -> int:
    padding = align4(len(binary)) - len(binary)
    if padding:
        binary.extend(b"\x00" * padding)
    view = {"buffer": 0, "byteOffset": len(binary), "byteLength": len(payload)}
    if target is not None:
        view["target"] = target
    doc["bufferViews"].append(view)
    binary.extend(payload)
    return len(doc["bufferViews"]) - 1


def append_accessor(
    doc: dict[str, Any],
    binary: bytearray,
    values: list[Any],
    component_type: int,
    type_name: str,
    *,
    target: int | None = None,
    min_value: list[Any] | None = None,
    max_value: list[Any] | None = None,
) -> int:
    payload = pack_accessor(values, component_type, type_name)
    view_index = append_buffer_view(doc, binary, payload, target=target)
    accessor = {
        "bufferView": view_index,
        "componentType": component_type,
        "count": len(values),
        "type": type_name,
    }
    if min_value is not None:
        accessor["min"] = min_value
    if max_value is not None:
        accessor["max"] = max_value
    doc["accessors"].append(accessor)
    return len(doc["accessors"]) - 1


def image_bytes(doc: dict[str, Any], binary: bytes, image_index: int) -> bytes:
    image = doc["images"][image_index]
    if "bufferView" not in image:
        raise ValueError(f"Image {image_index} is external; embedded images are required")
    view = doc["bufferViews"][image["bufferView"]]
    start = view.get("byteOffset", 0)
    return binary[start : start + view["byteLength"]]
