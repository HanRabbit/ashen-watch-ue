#!/usr/bin/env python3
"""Static validation for the cinematic courtyard/chapel surface pass.

This checker does not launch Unreal. It verifies the source scans, ARM packing,
GLB UV contract, measured physical repeat scales, the C++ runtime binding table,
and the generated MI package-name set. Output is concise JSON and is also written
next to this script for hand-off.
"""
from __future__ import annotations

import ast
import hashlib
import json
import re
import struct
import sys
from pathlib import Path
from typing import Any

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / 'Tools' / 'ue' / 'build_three_playable_scene_surfaces.py'
RUNTIME = ROOT / 'Source' / 'AshenWatch' / 'Private' / 'AshThreeSceneMaterials.cpp'
STAGED = ROOT / 'SourceArt' / 'cinematic_surfaces'
MANIFEST = STAGED / 'manifest.json'
SOURCE_ART = ROOT / 'SourceArt' / 'three'
OUTPUT = ROOT / 'Tools' / 'cinematic_surfaces' / 'validation.latest.json'

COMPONENTS = {
    5120: ('b', 1), 5121: ('B', 1), 5122: ('h', 2),
    5123: ('H', 2), 5125: ('I', 4), 5126: ('f', 4),
}
DIMS = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def require(ok: bool, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def read_glb(path: Path) -> tuple[dict[str, Any], bytes]:
    raw = path.read_bytes()
    require(raw[:4] == b'glTF', f'Not a GLB: {path}')
    total, = struct.unpack_from('<I', raw, 8)
    offset = 12
    gltf = None
    binary = b''
    while offset < total:
        length, chunk_type = struct.unpack_from('<II', raw, offset)
        payload = raw[offset + 8:offset + 8 + length]
        if chunk_type == 0x4E4F534A:
            gltf = json.loads(payload)
        elif chunk_type == 0x004E4942:
            binary = payload
        offset += 8 + length
    require(gltf is not None, f'Missing JSON chunk: {path}')
    return gltf, binary


def accessor(gltf: dict[str, Any], binary: bytes, index: int) -> list[tuple[float, ...]]:
    desc = gltf['accessors'][index]
    require('bufferView' in desc, f'Sparse accessor unsupported: {index}')
    view = gltf['bufferViews'][desc['bufferView']]
    fmt, size = COMPONENTS[int(desc['componentType'])]
    width = DIMS[str(desc['type'])]
    stride = int(view.get('byteStride', width * size))
    start = int(view.get('byteOffset', 0)) + int(desc.get('byteOffset', 0))
    return [
        struct.unpack_from('<' + fmt * width, binary, start + item * stride)
        for item in range(int(desc['count']))
    ]


def uv_meters_per_unit(gltf: dict[str, Any], binary: bytes, material_index: int) -> tuple[float, int, int]:
    samples: list[tuple[float, float]] = []
    positive = negative = 0
    for mesh in gltf.get('meshes', []):
        for primitive in mesh.get('primitives', []):
            if int(primitive.get('material', -1)) != material_index:
                continue
            positions = accessor(gltf, binary, int(primitive['attributes']['POSITION']))
            uvs = accessor(gltf, binary, int(primitive['attributes']['TEXCOORD_0']))
            if 'indices' in primitive:
                indices = [int(row[0]) for row in accessor(gltf, binary, int(primitive['indices']))]
            else:
                indices = list(range(len(positions)))
            for triangle in range(0, len(indices) - 2, 3):
                corners = indices[triangle:triangle + 3]
                p = [positions[i] for i in corners]
                uv = [uvs[i] for i in corners]
                det = ((uv[1][0] - uv[0][0]) * (uv[2][1] - uv[0][1])
                       - (uv[1][1] - uv[0][1]) * (uv[2][0] - uv[0][0]))
                if det > 1e-12:
                    positive += 1
                elif det < -1e-12:
                    negative += 1
                edge_a = [float(p[1][axis]) - float(p[0][axis]) for axis in range(3)]
                edge_b = [float(p[2][axis]) - float(p[0][axis]) for axis in range(3)]
                cross = (
                    edge_a[1] * edge_b[2] - edge_a[2] * edge_b[1],
                    edge_a[2] * edge_b[0] - edge_a[0] * edge_b[2],
                    edge_a[0] * edge_b[1] - edge_a[1] * edge_b[0],
                )
                area = 0.5 * sum(value * value for value in cross) ** 0.5
                if area <= 1e-9:
                    continue
                for a, b in ((0, 1), (1, 2), (2, 0)):
                    length = sum((float(p[a][axis]) - float(p[b][axis])) ** 2 for axis in range(3)) ** 0.5
                    uv_length = sum((float(uv[a][axis]) - float(uv[b][axis])) ** 2 for axis in range(2)) ** 0.5
                    if length > 1e-5 and uv_length > 1e-6:
                        samples.append((length / uv_length, area))
    require(len(samples) >= 12, f'Material {material_index}: too few UV edges')
    ordered = sorted(samples, key=lambda sample: sample[0])
    total_area = sum(area for _, area in ordered)
    accumulator = 0.0
    for ratio, area in ordered:
        accumulator += area
        if accumulator >= total_area * 0.5:
            return float(ratio), positive, negative
    return float(ordered[-1][0]), positive, negative


def extract_script_contract() -> tuple[dict[str, Any], dict[str, Any], list[dict[str, Any]], str]:
    source = SCRIPT.read_text()
    tree = ast.parse(source)
    values: dict[str, Any] = {}
    for node in tree.body:
        name = None
        value = None
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            name = node.targets[0].id
            value = node.value
        elif isinstance(node, ast.AnnAssign) and isinstance(node.target, ast.Name):
            name = node.target.id
            value = node.value
        if name in ('SCAN_SETS', 'GRADES', 'ARCH', 'FLOOR', 'LANDMARK', 'WELL') and value is not None:
            values[name] = ast.literal_eval(value)

    def layer_material(layer: str, index: int) -> str:
        return f'/Game/ThreeOriginal/{layer}/{layer}/Materials/{layer}_{index}'

    def mapping(mesh: str, slot: int, src: str, mi: str, grade: str, glb: str,
                material_index: int, scan: str, use_ao: bool = True,
                target_repeat_m: float | None = None) -> dict[str, Any]:
        return {
            'mesh': mesh, 'slot': slot, 'source': src, 'mi': mi, 'grade': grade,
            'glb': glb, 'material_index': material_index, 'scan': scan,
            'use_ao': use_ao, 'target_repeat_m': target_repeat_m,
        }

    mappings_node = next(
        node.value for node in tree.body
        if isinstance(node, ast.Assign) and any(
            isinstance(target, ast.Name) and target.id == 'MAPPINGS' for target in node.targets)
    )
    env = {**values, 'mapping': mapping, 'layer_material': layer_material}
    mappings = eval(compile(ast.Expression(mappings_node), str(SCRIPT), 'eval'), {'__builtins__': {}}, env)
    return values['SCAN_SETS'], values['GRADES'], mappings, source


def parse_runtime_bindings() -> list[dict[str, Any]]:
    text = RUNTIME.read_text()
    pattern = re.compile(
        r'\{\s*TEXT\("([^"]+)"\),\s*(\d+),\s*TEXT\("([^"]+)"\),\s*TEXT\("([^"]+)"\)\s*\}',
        re.MULTILINE,
    )
    rows = []
    for mesh, slot, source, replacement in pattern.findall(text):
        rows.append({
            'mesh': mesh, 'slot': int(slot), 'source': source,
            'mi_path': replacement, 'mi': replacement.rsplit('/', 1)[-1],
        })
    require(rows, 'No runtime material bindings parsed from AshThreeSceneMaterials.cpp')
    return rows


def content_path(package: str) -> Path:
    require(package.startswith('/Game/'), f'Not a /Game package: {package}')
    return ROOT / 'Content' / package.removeprefix('/Game/').lstrip('/')


def validate_manifest() -> dict[str, Any]:
    manifest = json.loads(MANIFEST.read_text())
    require(manifest.get('license') == 'CC0-1.0', 'Scan manifest license is not CC0-1.0')
    count = 0
    for scan, entry in manifest['scans'].items():
        for role, info in entry['files'].items():
            path = STAGED / scan / info['name']
            require(path.is_file(), f'Missing staged texture: {path}')
            require(sha256(path) == info['sha256'], f'Hash mismatch: {path}')
            with Image.open(path) as image:
                require(list(image.size) == [info['width'], info['height']], f'Size mismatch: {path}')
                if role == 'arm':
                    rgb = image.convert('RGB')
                    bands = rgb.split()
                    require(bands[2].getextrema() == (0, 0), f'ARM blue channel is not zero: {path}')
                    require(bands[0].getextrema()[1] > 0, f'ARM AO channel is empty: {path}')
                    require(bands[1].getextrema()[1] > 0, f'ARM roughness channel is empty: {path}')
            count += 1
    return {'scan_sets': len(manifest['scans']), 'files': count, 'manifest_sha256': sha256(MANIFEST)}


def main() -> None:
    scans, grades, mappings, script_source = extract_script_contract()
    bindings = parse_runtime_bindings()
    # The gatehouse has a separately authored master, not a generated variation.
    gate_materials = [r for r in bindings if r['mi_path'] == '/Game/ThreePlayable/Gatehouse/M_AW_WebGateFlags']
    require(len(gate_materials) == 1 and gate_materials[0]['slot'] == 15 and
            gate_materials[0]['mesh'] == '/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture' and
            gate_materials[0]['source'] == '/Game/ThreeOriginal/architecture/architecture/Materials/architecture_15' and
            content_path(gate_materials[0]['mi_path']).with_suffix('.uasset').is_file(), 'Missing authored gatehouse flags')
    runtime = [r for r in bindings if r not in gate_materials]
    manifest_result = validate_manifest()

    require(len(mappings) == 33, f'Expected 33 slots, found {len(mappings)}')
    require(len({row['mi'] for row in mappings}) == 32, 'Expected 32 distinct generated MIs')
    require(len(runtime) == 33, f'Runtime binding table has {len(runtime)} rows, expected 33')
    require(len({row['mi'] for row in runtime}) == 32, 'Runtime table does not expose 32 distinct MIs')

    mapping_keys = {(row['mesh'], row['slot'], row['source'], row['mi']) for row in mappings}
    runtime_keys = {(row['mesh'], row['slot'], row['source'], row['mi']) for row in runtime}
    require(mapping_keys == runtime_keys,
            f'Generator/runtime binding mismatch: generator-only={sorted(mapping_keys - runtime_keys)} '
            f'runtime-only={sorted(runtime_keys - mapping_keys)}')

    for row in mappings:
        require(row['grade'] in grades, f"Unknown grade {row['grade']}")
        require(row['scan'] in scans, f"Unknown scan {row['scan']}")
        require(content_path(row['mesh']).with_suffix('.uasset').is_file(), f"Missing mesh: {row['mesh']}")
        require(content_path(row['source']).with_suffix('.uasset').is_file(), f"Missing source MI: {row['source']}")

    glb_cache: dict[str, tuple[dict[str, Any], bytes]] = {}
    scale_rows = []
    for row in mappings:
        key = row['glb']
        if key not in glb_cache:
            path = SOURCE_ART / ('doors/Doors.glb' if key == 'doors' else f'{key}.glb')
            glb_cache[key] = read_glb(path)
        gltf, binary = glb_cache[key]
        material_index = int(row['material_index'])
        material = gltf['materials'][material_index]
        for texture_info in (
            material.get('pbrMetallicRoughness', {}).get('baseColorTexture'),
            material.get('pbrMetallicRoughness', {}).get('metallicRoughnessTexture'),
            material.get('normalTexture'),
            material.get('occlusionTexture'),
        ):
            if texture_info:
                require(int(texture_info.get('texCoord', 0)) == 0, f'{key} material {material_index}: non-UV0')
                require('KHR_texture_transform' not in texture_info.get('extensions', {}),
                        f'{key} material {material_index}: unsupported texture transform')
        authored, positive, negative = uv_meters_per_unit(gltf, binary, material_index)
        target = float(row['target_repeat_m'] or grades[row['grade']]['target_repeat_m'])
        uv_scale = authored / target
        require(0.04 <= uv_scale <= 8.0, f"{row['mi']}: implausible UV scale {uv_scale}")
        scale_rows.append({
            'mi': row['mi'], 'scan': row['scan'], 'grade': row['grade'],
            'authored_repeat_m': round(authored, 5), 'target_repeat_m': round(target, 5),
            'uv_scale': round(uv_scale, 5),
            'uv_positive_triangles': positive, 'uv_negative_triangles': negative,
        })

    for scan_name, scan in scans.items():
        if scan['mode'] == 'existing':
            for role, package in scan['textures'].items():
                require(content_path(package).with_suffix('.uasset').is_file(),
                        f'Missing existing texture {package}')
        else:
            require(scan['source_scan'] in json.loads(MANIFEST.read_text())['scans'],
                    f"Manifest missing {scan['source_scan']}")

    shader_contract = {
        'per_instance_random': 'MaterialExpressionPerInstanceRandom' in script_source,
        'uv_rotation_sin_cos': all(name in script_source for name in (
            'MaterialExpressionCosine', 'MaterialExpressionSine')),
        'sin_cos_radian_period': script_source.count("set_if_present(node, 'period', 6.283185307179586)") == 2,
        'inverse_normal_rotation': 'rotated_normal_xy(' in script_source,
        'derive_normal_z': 'MaterialExpressionDeriveNormalZ' in script_source,
        'normal_compression': 'TC_NORMALMAP' in script_source,
        'arm_masks_compression': 'TC_MASKS' in script_source,
        'world_noise': 'MaterialExpressionNoise' in script_source,
        'source_binding_preflight': 'ASH_SCENE_SURFACE_SOURCE_BINDINGS_OK' in script_source,
        'texture_setter_readback_contract': (
            'require(MEL.set_material_instance_texture_parameter_value(' not in script_source
            and 'setter={setter_result}' in script_source
            and 'readback={package_path(readback)' in script_source
            and 'override flag missing' in script_source
        ),
        'no_map_save': 'save_current_level' not in script_source,
        'no_light_or_fog_edit': all(token not in script_source for token in (
            'DirectionalLight', 'SkyLight', 'ExponentialHeightFog', 'save_current_level')),
    }
    require(all(shader_contract.values()), f'Shader contract failed: {shader_contract}')

    result = {
        'status': 'ok',
        'script_sha256': sha256(SCRIPT),
        'runtime_binding_rows': len(bindings),
        'authored_gatehouse_bindings': len(gate_materials),
        'generator_binding_rows': len(mappings),
        'distinct_generated_mis': len({row['mi'] for row in mappings}),
        'scan_sets': manifest_result['scan_sets'],
        'staged_texture_files': manifest_result['files'],
        'manifest_sha256': manifest_result['manifest_sha256'],
        'shader_contract': shader_contract,
        'uv_scale_range': {
            'min': min(row['uv_scale'] for row in scale_rows),
            'max': max(row['uv_scale'] for row in scale_rows),
        },
        'materials': scale_rows,
    }
    OUTPUT.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n')
    print(json.dumps({
        key: result[key] for key in (
            'status', 'runtime_binding_rows', 'generator_binding_rows',
            'distinct_generated_mis', 'scan_sets', 'staged_texture_files',
            'uv_scale_range', 'script_sha256', 'manifest_sha256',
        )
    }, indent=2, sort_keys=True))


if __name__ == '__main__':
    try:
        main()
    except Exception as error:
        print(f'CINEMATIC_SURFACE_VALIDATION_FAILED: {error}', file=sys.stderr)
        raise SystemExit(1)
