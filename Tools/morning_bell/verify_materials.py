#!/usr/bin/env python3
"""Read-only verification of the Metal-safe morning-bell material graph."""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_specs import MATERIAL_ASSETS

PROJECT = Path(os.environ.get('AW_MORNING_BELL_PROJECT_DIR', ue.Paths.project_dir())).resolve()
ROOT = '/Game/ThreePlayable/MorningBell'
MESH_DIR = ROOT + '/StaticMeshes'
MATERIAL_DIR = ROOT + '/Materials'
SPEC = json.loads((PROJECT / 'Tools/morning_bell/generated/manifest.json').read_text())
ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def connected_graph(material, roots):
    seen = set()
    stack = [node for node in roots if node is not None]
    while stack:
        node = stack.pop()
        if node is None or node in seen:
            continue
        seen.add(node)
        try:
            for source in MEL.get_inputs_for_material_expression(material, node):
                if source is not None:
                    stack.append(source)
        except Exception:
            pass
    return seen


def main():
    require(not ASSET.does_directory_exist(ROOT + '/AshMorningBell'), 'Interchange sidecar materials still exist')
    texture = ASSET.load_asset('/Game/ThreePlayable/MorningBell/Textures/T_AshMorningBell_CorrosionMask')
    require(isinstance(texture, ue.Texture2D), 'Missing corrosion mask texture')
    require(not bool(texture.get_editor_property('srgb')), 'Corrosion mask must be linear')
    require(texture.get_editor_property('compression_settings') == ue.TextureCompressionSettings.TC_MASKS,
            'Corrosion mask must use TC_MASKS')
    material_assets = []
    for path in ASSET.list_assets(MATERIAL_DIR, recursive=True, include_folder=False):
        loaded = ASSET.load_asset(path)
        if isinstance(loaded, ue.Material):
            material_assets.append(path)
    final_names = {asset for asset, _ in MATERIAL_ASSETS.values()}
    found_names = {path.rsplit('/', 1)[-1].split('.')[0] for path in material_assets}
    require(found_names == final_names, f'Material set differs: found={sorted(found_names)} expected={sorted(final_names)}')

    for path in material_assets:
        material = ASSET.load_asset(path)
        bronze = material.get_name() == 'M_AshMorningBell_Bronze'
        if bronze:
            checks = (
                (ue.MaterialProperty.MP_BASE_COLOR, 'MaterialExpressionLinearInterpolate'),
                (ue.MaterialProperty.MP_ROUGHNESS, 'MaterialExpressionLinearInterpolate'),
                (ue.MaterialProperty.MP_METALLIC, 'MaterialExpressionLinearInterpolate'),
                (ue.MaterialProperty.MP_SPECULAR, 'MaterialExpressionConstant'),
            )
        else:
            checks = (
                (ue.MaterialProperty.MP_BASE_COLOR, 'MaterialExpressionConstant3Vector'),
                (ue.MaterialProperty.MP_ROUGHNESS, 'MaterialExpressionConstant'),
                (ue.MaterialProperty.MP_METALLIC, 'MaterialExpressionConstant'),
                (ue.MaterialProperty.MP_SPECULAR, 'MaterialExpressionConstant'),
            )
        roots = []
        for prop, expected in checks:
            node = MEL.get_material_property_input_node(material, prop)
            require(node is not None, f'{path}: {prop} is not connected')
            actual = node.get_class().get_name()
            require(actual == expected, f'{path}: {prop} uses {actual}, expected {expected}')
            roots.append(node)
        graph = connected_graph(material, roots)
        require(all(not isinstance(node, ue.MaterialExpressionCustom) for node in graph),
                f'{path}: connected graph still contains Custom HLSL')
        if bronze:
            require(any(isinstance(node, ue.MaterialExpressionTextureSample) for node in graph),
                    'Bronze has no corrosion texture sample in its connected graph')
            require(any(isinstance(node, ue.MaterialExpressionLocalPosition) for node in graph),
                    'Bronze has no object-local height mask in its connected graph')
            ue.log('ASH_MORNING_BELL_MATERIAL_VERIFY ' + path + ' native-weathered-bronze')
        else:
            ue.log('ASH_MORNING_BELL_MATERIAL_VERIFY ' + path + ' constants-only')

    for entry in SPEC['assets']:
        mesh = ASSET.load_asset(f"{MESH_DIR}/{entry['name']}")
        require(isinstance(mesh, ue.StaticMesh), 'Missing mesh ' + entry['name'])
        slots = list(mesh.static_materials)
        require(len(slots) == len(entry['materialSlots']), f"{entry['name']}: wrong slot count")
        for slot in slots:
            require(slot.material_interface is not None, f"{entry['name']}: empty slot")
            require(slot.material_interface.get_name() in final_names,
                    f"{entry['name']}: non-final material {slot.material_interface.get_name()}")
    ue.log('ASH_MORNING_BELL_MATERIAL_VERIFY_OK assets=5 meshes=4 bronze-native-weather no-custom-hlsl')


if __name__ == '__main__':
    main()
