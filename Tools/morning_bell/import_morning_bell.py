#!/usr/bin/env python3
"""Import the standalone morning-bell model and author its UE materials.

Run with:
  /Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd \
    /Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject \
    -run=pythonscript -script=Tools/morning_bell/import_morning_bell.py \
    -unattended -NullRHI -NoSourceControl

This script only touches:
  /Game/ThreePlayable/MorningBell/{StaticMeshes,Materials}

It never loads or saves a map. Set AW_MORNING_BELL_REIMPORT=1 to replace the
four mesh assets. Set AW_MORNING_BELL_VERIFY=1 for a read-only check.
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_specs import MATERIAL_ASSETS, MATERIAL_SPECS

PROJECT = Path(os.environ.get('AW_MORNING_BELL_PROJECT_DIR', ue.Paths.project_dir())).resolve()
SOURCE_DIR = PROJECT / 'Tools' / 'morning_bell' / 'generated'
GLB = SOURCE_DIR / 'AshMorningBell.glb'
SPEC = json.loads((SOURCE_DIR / 'manifest.json').read_text())
ROOT = '/Game/ThreePlayable/MorningBell'
MESH_DIR = ROOT + '/StaticMeshes'
MATERIAL_DIR = ROOT + '/Materials'
VERIFY_ONLY = os.environ.get('AW_MORNING_BELL_VERIFY') == '1'
REIMPORT = os.environ.get('AW_MORNING_BELL_REIMPORT') == '1'

ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()

EXPECTED = {entry['name']: entry for entry in SPEC['assets']}
MATERIAL_ORDER = SPEC['materials']


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def mesh_path(name):
    return f'{MESH_DIR}/{name}'


def material_path(source_name):
    return f'{MATERIAL_DIR}/{MATERIAL_ASSETS[source_name][0]}'


def make_dirs():
    if VERIFY_ONLY:
        return
    for folder in (MESH_DIR, MATERIAL_DIR):
        if not ASSET.does_directory_exist(folder):
            require(ASSET.make_directory(folder), 'Cannot create ' + folder)


def constants_by_desc(material):
    result = {}
    for node in MEL.get_material_expressions(material):
        if isinstance(node, ue.MaterialExpressionConstant3Vector):
            try:
                key = str(node.get_editor_property('desc'))
            except Exception:
                key = ''
            if key:
                result[key] = node
        elif isinstance(node, ue.MaterialExpressionConstant):
            try:
                key = str(node.get_editor_property('desc'))
            except Exception:
                key = ''
            if key:
                result[key] = node
    return result


def set_desc(node, value):
    try:
        node.set_editor_property('desc', value)
    except Exception:
        pass


def get_or_create_constant3(material, nodes, desc, color):
    node = nodes.get(desc)
    if not isinstance(node, ue.MaterialExpressionConstant3Vector):
        node = MEL.create_material_expression(material, ue.MaterialExpressionConstant3Vector, -520, -180)
        set_desc(node, desc)
    node.set_editor_property('constant', ue.LinearColor(color[0], color[1], color[2], 1.0))
    return node


def get_or_create_scalar(material, nodes, desc, value, x, y):
    node = nodes.get(desc)
    if not isinstance(node, ue.MaterialExpressionConstant):
        node = MEL.create_material_expression(material, ue.MaterialExpressionConstant, x, y)
        set_desc(node, desc)
    node.set_editor_property('r', float(value))
    return node


def connect_property(source, prop):
    require(MEL.connect_material_property(source, '', prop),
            f'Cannot connect {source.get_name()} to {prop}')


def create_or_update_material(source_name, kind):
    asset_name = MATERIAL_ASSETS[source_name][0]
    path = material_path(source_name)
    if ASSET.does_asset_exist(path):
        material = ASSET.load_asset(path)
        require(isinstance(material, ue.Material), f'{path} must stay a UMaterial')
        if VERIFY_ONLY:
            return material
        material.modify()
    else:
        require(not VERIFY_ONLY, 'Missing material in verify-only mode: ' + path)
        material = TOOLS.create_asset(asset_name, MATERIAL_DIR, ue.Material, ue.MaterialFactoryNew())
        require(isinstance(material, ue.Material), 'Cannot create ' + path)

    # Metal-safe material graph: built-in PBR constants only.  Do not delete
    # existing expressions here; older custom nodes may remain disconnected but
    # cannot emit HLSL or break SM5/SM6 cook.
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('two_sided', False)
    material.set_editor_property('used_with_instanced_static_meshes', False)
    base_color, roughness, metallic, specular = MATERIAL_SPECS[kind]
    nodes = constants_by_desc(material)
    base = get_or_create_constant3(material, nodes, 'MB_BASE', base_color)
    rough = get_or_create_scalar(material, nodes, 'MB_ROUGH', roughness, -520, -50)
    metal = get_or_create_scalar(material, nodes, 'MB_METAL', metallic, -520, 40)
    spec = get_or_create_scalar(material, nodes, 'MB_SPEC', specular, -520, 130)
    connect_property(base, ue.MaterialProperty.MP_BASE_COLOR)
    connect_property(rough, ue.MaterialProperty.MP_ROUGHNESS)
    connect_property(metal, ue.MaterialProperty.MP_METALLIC)
    connect_property(spec, ue.MaterialProperty.MP_SPECULAR)
    usage = ue.MaterialUsage.MATUSAGE_STATIC_MESH
    if hasattr(MEL, 'set_base_material_usage'):
        MEL.set_base_material_usage(material, usage)
    else:
        MEL.set_material_usage(material, usage)
    errors = MEL.recompile_material(material)
    require(not errors, f'{asset_name} compile errors: ' + '; '.join(str(e) for e in errors))
    require(ASSET.save_loaded_asset(material, False), 'Cannot save ' + path)
    ue.log(f'ASH_MORNING_BELL_MATERIAL {path} kind={kind} metal-safe-constants')
    return material


def load_materials():
    result = {}
    for source_name, (_, kind) in MATERIAL_ASSETS.items():
        if VERIFY_ONLY:
            require(ASSET.does_asset_exist(material_path(source_name)), 'Missing material: ' + material_path(source_name))
        result[source_name] = create_or_update_material(source_name, kind)
    return result


def find_imported_meshes(task):
    found = {}
    for object_path in task.imported_object_paths:
        loaded = ASSET.load_asset(str(object_path))
        if isinstance(loaded, ue.StaticMesh):
            found[loaded.get_name()] = loaded
    return found


def import_meshes():
    missing = [name for name in EXPECTED if not ASSET.does_asset_exist(mesh_path(name))]
    if VERIFY_ONLY:
        require(not missing, 'Missing mesh assets: ' + ', '.join(missing))
        return
    if not missing and not REIMPORT:
        return

    if REIMPORT:
        for name in EXPECTED:
            path = mesh_path(name)
            if ASSET.does_asset_exist(path):
                require(ASSET.delete_asset(path), 'Cannot replace ' + path)

    require(GLB.is_file(), 'Missing generated GLB: ' + str(GLB))
    task = ue.AssetImportTask()
    task.filename = str(GLB)
    task.destination_path = ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    TOOLS.import_asset_tasks([task])
    require(task.imported_object_paths, 'Interchange imported no morning-bell assets from ' + str(GLB))
    ue.log('ASH_MORNING_BELL_IMPORTED_PATHS ' + '; '.join(str(p) for p in task.imported_object_paths))

    imported = find_imported_meshes(task)
    for name in EXPECTED:
        loaded = imported.get(name)
        if loaded is None:
            candidates = [
                path for path in ASSET.list_assets(ROOT, recursive=True, include_folder=False)
                if path.rsplit('/', 1)[-1].split('.')[0] == name
            ]
            require(len(candidates) == 1, f'Expected one imported mesh named {name}, found {candidates}')
            loaded = ASSET.load_asset(candidates[0])
            require(isinstance(loaded, ue.StaticMesh), f'{name} imported as {type(loaded)}')
        target = mesh_path(name)
        if loaded.get_path_name().split('.')[0] != target:
            if ASSET.does_asset_exist(target):
                require(ASSET.delete_asset(target), 'Cannot replace ' + target)
            require(ASSET.rename_asset(loaded.get_path_name().split('.')[0], target), f'Cannot move {name} to {target}')


def disable_nanite(mesh):
    settings = mesh.get_editor_property('nanite_settings').copy()
    if settings.enabled and not VERIFY_ONLY:
        settings.enabled = False
        mesh.set_editor_property('nanite_settings', settings)
        require(ASSET.save_loaded_asset(mesh, False), 'Cannot persist non-Nanite mesh: ' + mesh.get_name())
    require(not mesh.get_editor_property('nanite_settings').enabled,
            'Morning-bell mesh must not use Nanite: ' + mesh.get_name())


def verify_mesh(entry, materials):
    name = entry['name']
    path = mesh_path(name)
    mesh = ASSET.load_asset(path)
    require(isinstance(mesh, ue.StaticMesh), 'Missing StaticMesh: ' + path)
    disable_nanite(mesh)
    count = mesh.get_num_triangles(0)
    expected_tris = entry['triangles']
    require(0.97 * expected_tris <= count <= 1.01 * expected_tris,
            f"{name}: UE LOD0 {count} differs from authored {expected_tris}")

    expected_slots = entry['materialSlots']
    slots = list(mesh.static_materials)
    require(len(slots) == len(expected_slots), f'{name}: slots {len(slots)} != expected {len(expected_slots)}')
    if not VERIFY_ONLY:
        for index, material_name in enumerate(expected_slots):
            require(material_name in materials, 'Missing authored material ' + material_name)
            mesh.set_material(index, materials[material_name])
        require(ASSET.save_loaded_asset(mesh, False), 'Cannot save ' + path)

    slots = list(mesh.static_materials)
    for index, material_name in enumerate(expected_slots):
        slot = slots[index]
        require(slot.material_interface, f'{name}: empty slot {index}')
        asset_name = MATERIAL_ASSETS[material_name][0]
        require(slot.material_interface.get_name() == asset_name,
                f'{name}: slot {index} is {slot.material_interface.get_name()} != {asset_name}')

    # Bounds are verified loosely here because Interchange may remove degenerate
    # triangles or reorder axes; the import log prints exact values for review.
    bounds = mesh.get_bounding_box()
    expected_min = entry['ueBoxCm']['min']
    expected_max = entry['ueBoxCm']['max']
    drift_min = max(abs(v - expected_min[i]) for i, v in enumerate((bounds.min.x, bounds.min.y, bounds.min.z)))
    drift_max = max(abs(v - expected_max[i]) for i, v in enumerate((bounds.max.x, bounds.max.y, bounds.max.z)))
    ue.log(f'ASH_MORNING_BELL_MESH {name}: tris={count} slots={len(slots)} bounds={bounds.min}..{bounds.max} drift=({drift_min:.2f},{drift_max:.2f})cm')
    require(drift_min < 6.0 and drift_max < 6.0, f'{name}: unexpected imported bounds drift')


def cleanup_import_sidecars():
    if VERIFY_ONLY:
        return
    # Interchange first creates its own source materials beside the meshes.
    # The mesh slots now point at the authored M_ assets, so these duplicates
    # are safe to remove and would otherwise be easy to confuse with the final set.
    for path in list(ASSET.list_assets(ROOT + '/AshMorningBell', recursive=True, include_folder=False)):
        loaded = ASSET.load_asset(path)
        if isinstance(loaded, ue.Material):
            if not ASSET.delete_asset(path):
                ue.log_warning('ASH_MORNING_BELL could not remove interchange material ' + path)
    for source_name in MATERIAL_ASSETS:
        old = f'{MATERIAL_DIR}/{source_name}'
        if ASSET.does_asset_exist(old):
            require(ASSET.delete_asset(old), 'Cannot remove obsolete material ' + old)


def verify_class_reference():
    # The C++ actor is compiled separately. In editor runs the generated class
    # is discoverable; this check is informative rather than a hard failure so
    # first-time import can run before a full editor build.
    try:
        cls = ue.load_class(None, '/Script/AshenWatch.AshMorningBell')
    except Exception as exc:
        ue.log_warning(f'ASH_MORNING_BELL_CLASS lookup unavailable: {exc}')
        return
    if cls:
        ue.log('ASH_MORNING_BELL_CLASS /Script/AshenWatch.AshMorningBell')
    else:
        ue.log_warning('ASH_MORNING_BELL_CLASS not loaded yet; build the editor target after importing assets')


def main():
    require(SPEC.get('version') == 1, 'Unsupported manifest version')
    require(GLB.is_file(), 'Missing generated GLB: ' + str(GLB))
    require(set(EXPECTED) == {
        'SM_AshMorningBell_Frame', 'SM_AshMorningBell_Bell',
        'SM_AshMorningBell_Clapper', 'SM_AshMorningBell_Rope',
    }, 'Unexpected mesh manifest')
    make_dirs()
    materials = load_materials()
    import_meshes()
    for entry in SPEC['assets']:
        verify_mesh(entry, materials)
    cleanup_import_sidecars()
    verify_class_reference()
    ue.log('ASH_MORNING_BELL_IMPORT_OK ' + ROOT + (' (readback)' if VERIFY_ONLY else ' (assets only; no map touched)'))


if __name__ == '__main__':
    main()
