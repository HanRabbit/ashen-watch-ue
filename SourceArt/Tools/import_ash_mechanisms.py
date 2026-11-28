"""Import the standalone Ash mechanism source art into the UE content tree.

Run with UnrealEditor-Cmd -run=pythonscript. This script intentionally does not
load, save, duplicate, or otherwise touch a level/map. It only creates/updates:

    /Game/ThreePlayable/Mechanisms/StaticMeshes/*
    /Game/ThreePlayable/Mechanisms/AshMechanisms/Materials/*

Set AW_MECH_REIMPORT=1 to replace existing mechanism static meshes.
Set AW_MECH_VERIFY=1 for a read-only asset/bounds/material check.
"""
import json
import os
from pathlib import Path
import unreal as ue

PROJECT = Path(os.environ.get('AW_MECH_PROJECT_DIR', ue.Paths.project_dir())).resolve()
SOURCE_DIR = PROJECT / 'Saved' / 'MechanismExport'
SPEC = json.loads((SOURCE_DIR / 'mechanisms.json').read_text())
SOURCE_GLB = SOURCE_DIR / SPEC['glb']
TARGET_ROOT = '/Game/ThreePlayable/Mechanisms'
MESH_DIR = TARGET_ROOT + '/StaticMeshes'
MATERIAL_DIR = TARGET_ROOT + '/Materials'
CHAIN_IRON_PATH = MATERIAL_DIR + '/M_AW_Mechanism_ChainIron'
VERIFY_ONLY = os.environ.get('AW_MECH_VERIFY') == '1'
REIMPORT = os.environ.get('AW_MECH_REIMPORT') == '1'

asset = ue.EditorAssetLibrary


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def mesh_path(entry):
    return f'{MESH_DIR}/{entry["name"]}'


def list_meshes_under(root):
    result = {}
    if not asset.does_directory_exist(root):
        return result
    for path in asset.list_assets(root, recursive=True, include_folder=False):
        loaded = asset.load_asset(path)
        if isinstance(loaded, ue.StaticMesh):
            result[loaded.get_name()] = path
    return result


def imported_static_meshes(task):
    result = {}
    for object_path in task.imported_object_paths:
        loaded = asset.load_asset(str(object_path))
        if isinstance(loaded, ue.StaticMesh):
            result[loaded.get_name()] = loaded
    return result


def ensure_chain_iron_material():
    """Own UMaterial with the ISM shader permutation explicitly enabled."""
    if VERIFY_ONLY:
        require(asset.does_asset_exist(CHAIN_IRON_PATH), 'Missing ISM iron material: ' + CHAIN_IRON_PATH)
        material = ue.load_asset(CHAIN_IRON_PATH)
        require(isinstance(material, ue.Material), 'ISM iron must be a UMaterial: ' + CHAIN_IRON_PATH)
        require(material.get_editor_property('used_with_instanced_static_meshes'),
                'ISM iron material must enable used_with_instanced_static_meshes')
        return material

    if asset.does_asset_exist(CHAIN_IRON_PATH):
        material = ue.load_asset(CHAIN_IRON_PATH)
        if isinstance(material, ue.Material):
            material.set_editor_property('used_with_instanced_static_meshes', True)
            if not material.get_editor_property('used_with_instanced_static_meshes'):
                raise RuntimeError('Cannot enable ISM support on ' + CHAIN_IRON_PATH)
            require(asset.save_loaded_asset(material, False), 'Cannot save ' + CHAIN_IRON_PATH)
            return material
        require(asset.delete_asset(CHAIN_IRON_PATH), 'Cannot replace wrong-type material: ' + CHAIN_IRON_PATH)

    material = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        'M_AW_Mechanism_ChainIron', MATERIAL_DIR, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), 'Cannot create ' + CHAIN_IRON_PATH)
    mel = ue.MaterialEditingLibrary
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('two_sided', False)
    material.set_editor_property('used_with_instanced_static_meshes', True)

    base = mel.create_material_expression(material, ue.MaterialExpressionConstant3Vector, -420, -80)
    base.set_editor_property('constant', ue.LinearColor(0.022, 0.024, 0.028, 1.0))
    rough = mel.create_material_expression(material, ue.MaterialExpressionConstant, -420, 120)
    rough.set_editor_property('r', 0.84)
    metal = mel.create_material_expression(material, ue.MaterialExpressionConstant, -420, 220)
    metal.set_editor_property('r', 0.86)

    def connect(expression, prop):
        for output in ('', 'RGB'):
            try:
                if mel.connect_material_property(expression, output, prop):
                    return
            except Exception:
                pass
        raise RuntimeError(f'Cannot connect {expression.get_class().get_name()} to {prop}')

    connect(base, ue.MaterialProperty.MP_BASE_COLOR)
    connect(rough, ue.MaterialProperty.MP_ROUGHNESS)
    connect(metal, ue.MaterialProperty.MP_METALLIC)
    errors = mel.recompile_material(material)
    require(not errors, 'Chain iron material compile errors: ' + '; '.join(str(e) for e in errors))
    require(material.get_editor_property('used_with_instanced_static_meshes'),
            'Chain iron material did not retain ISM support flag')
    require(asset.save_loaded_asset(material, False), 'Cannot save ' + CHAIN_IRON_PATH)
    ue.log('ASH_MECHANISM_ISM_MATERIAL ' + CHAIN_IRON_PATH + ' (used_with_instanced_static_meshes=True)')
    return material

def import_source():
    discovered = list_meshes_under(TARGET_ROOT)
    expected = {entry['name'] for entry in SPEC['assets']}
    missing = expected - set(discovered)
    if VERIFY_ONLY:
        require(not missing, 'Missing mechanism meshes in verify-only mode: ' + ', '.join(sorted(missing)))
        return
    if not missing and not REIMPORT:
        return

    if REIMPORT:
        for path in list_meshes_under(MESH_DIR).values():
            require(asset.delete_asset(path), 'Cannot replace ' + path)

    task = ue.AssetImportTask()
    task.filename = str(SOURCE_GLB)
    # Interchange adds the GLB basename below this destination. We relocate the
    # static meshes to the stable public path used by the C++ constructors.
    task.destination_path = TARGET_ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, 'Interchange imported no mechanism assets from ' + str(SOURCE_GLB))

    imported = imported_static_meshes(task)
    ue.log('ASH_MECHANISM_IMPORTED_PATHS ' + '; '.join(str(p) for p in task.imported_object_paths))
    for entry in SPEC['assets']:
        name = entry['name']
        loaded = imported.get(name)
        if loaded is None:
            candidates = {path for path in asset.list_assets(TARGET_ROOT, recursive=True, include_folder=False)
                          if path.rsplit('/', 1)[-1].split('.')[0] == name}
            require(len(candidates) == 1, f'Expected exactly one imported mesh named {name}, found {sorted(candidates)}')
            loaded = asset.load_asset(next(iter(candidates)))
            require(isinstance(loaded, ue.StaticMesh), f'{name} imported as {type(loaded)}')
        target = mesh_path(entry)
        if loaded.get_path_name().split('.')[0] != target:
            if asset.does_asset_exist(target):
                require(asset.delete_asset(target), 'Cannot replace ' + target)
            require(asset.rename_asset(loaded.get_path_name().split('.')[0], target), f'Cannot move {name} to {target}')


def verify_mesh(entry):
    path = mesh_path(entry)
    mesh = ue.load_asset(path)
    require(isinstance(mesh, ue.StaticMesh), 'Missing StaticMesh: ' + path)
    settings = mesh.get_editor_property('nanite_settings').copy()
    if settings.enabled and not VERIFY_ONLY:
        settings.enabled = False
        mesh.set_editor_property('nanite_settings', settings)
        require(asset.save_loaded_asset(mesh, False), 'Cannot persist non-Nanite mechanism mesh: ' + path)
    require(not mesh.get_editor_property('nanite_settings').enabled,
            'Mechanism mesh must not use Nanite: ' + path)

    count = mesh.get_num_triangles(0)
    source_count = entry['triangles']
    # Interchange may cull a few degenerate source triangles. Keep a tight check
    # but allow that documented import behavior.
    require(0.85 * source_count <= count <= 1.01 * source_count,
            f'{entry["name"]}: UE LOD0 {count} differs from exported {source_count}')
    bounds = mesh.get_bounding_box()
    for actual, expected in zip((bounds.min, bounds.max), (entry['ueBoxCm']['min'], entry['ueBoxCm']['max'])):
        drift = max(abs(v - expected[i]) for i, v in enumerate((actual.x, actual.y, actual.z)))
        require(drift < 1.5, f'{entry["name"]}: bounds drift {drift:.3f} cm')
    slots = list(mesh.static_materials)
    require(slots, entry['name'] + ': no material slots')
    require(any(slot.material_interface for slot in slots), entry['name'] + ': empty material slots')
    if not VERIFY_ONLY:
        require(asset.save_loaded_asset(mesh, only_if_is_dirty=False), 'Cannot save ' + path)
    ue.log(f'ASH_MECHANISM {entry["name"]}: {count} tris, bounds={bounds.min}..{bounds.max}, '
           f'slots={len(slots)}')


require(SPEC.get('version') == 1, 'Unsupported mechanisms.json version')
require(SOURCE_GLB.is_file(), 'Missing exported mechanism GLB: ' + str(SOURCE_GLB))
require(len({entry['name'] for entry in SPEC['assets']}) == len(SPEC['assets']),
        'Duplicate mechanism mesh name in manifest')
require(len(SPEC['assets']) == 14, 'Manifest must contain the 14 authored mechanism meshes')

import_source()
ensure_chain_iron_material()
for entry in SPEC['assets']:
    verify_mesh(entry)
ue.log('ASH_MECHANISM_IMPORT_OK ' + MESH_DIR + (' (readback)' if VERIFY_ONLY else ' (assets only; no map touched)'))
