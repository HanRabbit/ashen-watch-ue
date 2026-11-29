#!/usr/bin/env python3
"""Repair the morning-bell PBR materials for Metal SM5/SM6 cooking.

The bell shell now uses one self-authored soft corrosion mask sampled through
the existing UV0, plus object-local Z masking to keep the struck lip and neck
clean.  The graph uses only native UE material nodes: no Custom HLSL.  The other
parts remain metal-safe PBR constants.  Old disconnected custom nodes do not
emit shader code.

Run once with UnrealEditor-Cmd; no Build.sh, no map load, no cook.
"""
from __future__ import annotations

import json
import os
import sys
from pathlib import Path

import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
from material_specs import BRONZE_WEATHERED, MATERIAL_ASSETS, MATERIAL_SPECS

PROJECT = Path(os.environ.get('AW_MORNING_BELL_PROJECT_DIR', ue.Paths.project_dir())).resolve()
ROOT = '/Game/ThreePlayable/MorningBell'
MESH_DIR = ROOT + '/StaticMeshes'
MATERIAL_DIR = ROOT + '/Materials'
TEXTURE_DIR = ROOT + '/Textures'
TEXTURE_ASSET = TEXTURE_DIR + '/T_AshMorningBell_CorrosionMask'
TEXTURE_SOURCE = PROJECT / 'Tools/morning_bell/generated/textures/T_AshMorningBell_CorrosionMask.png'
SPEC = json.loads((PROJECT / 'Tools/morning_bell/generated/manifest.json').read_text())
ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def constants_by_desc(material):
    result = {}
    for node in MEL.get_material_expressions(material):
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


def get_or_create_node(material, nodes, desc, klass, x, y):
    node = nodes.get(desc)
    if not isinstance(node, klass):
        node = MEL.create_material_expression(material, klass, x, y)
        set_desc(node, desc)
    return node


def connect(source, source_output, target, target_input=''):
    require(MEL.connect_material_expressions(source, source_output, target, target_input),
            f'Cannot connect {source.get_name()}:{source_output} to {target.get_name()}:{target_input}')


def connect_property(source, prop):
    require(MEL.connect_material_property(source, '', prop), f'Cannot connect {source.get_name()} to {prop}')


def mask_z(material, nodes):
    local = get_or_create_node(material, nodes, 'MB_LOCAL_POSITION', ue.MaterialExpressionLocalPosition, -1900, 560)
    try:
        local.set_editor_property('local_origin', ue.ELocalPositionOrigin.PRIMITIVE)
    except Exception:
        # Non-instanced static meshes already resolve LocalPosition to the
        # component origin; the default is acceptable on older 5.x builds.
        pass
    z = get_or_create_node(material, nodes, 'MB_LOCAL_Z', ue.MaterialExpressionComponentMask, -1700, 560)
    z.set_editor_property('r', False)
    z.set_editor_property('g', False)
    z.set_editor_property('b', True)
    z.set_editor_property('a', False)
    connect(local, '', z, '')
    return z


def ensure_corrosion_texture():
    require(TEXTURE_SOURCE.is_file(), 'Missing corrosion texture source: ' + str(TEXTURE_SOURCE))
    if not ASSET.does_directory_exist(TEXTURE_DIR):
        require(ASSET.make_directory(TEXTURE_DIR), 'Cannot create ' + TEXTURE_DIR)
    task = ue.AssetImportTask()
    task.filename = str(TEXTURE_SOURCE)
    task.destination_path = TEXTURE_DIR
    task.automated = True
    task.replace_existing = True
    task.save = True
    TOOLS.import_asset_tasks([task])
    require(task.imported_object_paths, 'Interchange imported no corrosion texture')
    texture = None
    for path in task.imported_object_paths:
        loaded = ASSET.load_asset(str(path))
        if isinstance(loaded, ue.Texture2D):
            texture = loaded
            break
    if texture is None and ASSET.does_asset_exist(TEXTURE_ASSET):
        texture = ASSET.load_asset(TEXTURE_ASSET)
    require(isinstance(texture, ue.Texture2D), 'Missing imported texture ' + TEXTURE_ASSET)
    texture.set_editor_property('srgb', False)
    texture.set_editor_property('compression_settings', ue.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property('filter', ue.TextureFilter.TF_BILINEAR)
    texture.set_editor_property('address_x', ue.TextureAddress.TA_WRAP)
    texture.set_editor_property('address_y', ue.TextureAddress.TA_WRAP)
    require(ASSET.save_loaded_asset(texture, False), 'Cannot save ' + texture.get_path_name())
    ue.log('ASH_MORNING_BELL_CORROSION_TEXTURE ' + texture.get_path_name() + ' linear=1 TC_MASKS')
    return texture


def apply_weathered_bronze(material, texture):
    values = BRONZE_WEATHERED
    material.modify()
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('two_sided', False)
    nodes = constants_by_desc(material)
    clean = get_or_create_constant3(material, nodes, 'MB_BASE', values['clean_color'])
    patina = get_or_create_constant3(material, nodes, 'MB_PATINA_COLOR', values['patina_color'])
    rough_clean = get_or_create_scalar(material, nodes, 'MB_ROUGH_CLEAN', values['clean_roughness'], -1500, 120)
    rough_lip = get_or_create_scalar(material, nodes, 'MB_ROUGH_LIP', values['lip_roughness'], -1500, 200)
    rough_patina = get_or_create_scalar(material, nodes, 'MB_ROUGH_PATINA', values['patina_roughness'], -1500, 280)
    metal_clean = get_or_create_scalar(material, nodes, 'MB_METAL_CLEAN', values['clean_metallic'], -1500, 360)
    metal_patina = get_or_create_scalar(material, nodes, 'MB_METAL_PATINA', values['patina_metallic'], -1500, 440)
    spec = get_or_create_scalar(material, nodes, 'MB_SPEC', values['specular'], -1500, 520)
    coverage = get_or_create_scalar(material, nodes, 'MB_COVERAGE', values['coverage'], -1500, 600)

    z = mask_z(material, nodes)
    shift = get_or_create_node(material, nodes, 'MB_Z_SHIFT', ue.MaterialExpressionAdd, -1480, 560)
    span = max(0.1, values['vertical_max_cm'] - values['vertical_min_cm'])
    shift.set_editor_property('const_b', -values['vertical_min_cm'])
    connect(z, '', shift, 'A')
    normalize = get_or_create_node(material, nodes, 'MB_Z_NORMALIZE', ue.MaterialExpressionMultiply, -1300, 560)
    normalize.set_editor_property('const_b', 1.0 / span)
    connect(shift, '', normalize, 'A')
    t = get_or_create_node(material, nodes, 'MB_HEIGHT_01', ue.MaterialExpressionClamp, -1120, 560)
    t.set_editor_property('min_default', 0.0)
    t.set_editor_property('max_default', 1.0)
    connect(normalize, '', t, '')

    lip = get_or_create_node(material, nodes, 'MB_LIP_MASK', ue.MaterialExpressionSmoothStep, -940, 560)
    lip.set_editor_property('const_min', 0.02)
    lip.set_editor_property('const_max', 0.23)
    connect(t, '', lip, 'Value')
    top_rise = get_or_create_node(material, nodes, 'MB_TOP_RISE', ue.MaterialExpressionSmoothStep, -940, 680)
    top_rise.set_editor_property('const_min', 0.74)
    top_rise.set_editor_property('const_max', 1.0)
    connect(t, '', top_rise, 'Value')
    top = get_or_create_node(material, nodes, 'MB_TOP_MASK', ue.MaterialExpressionOneMinus, -760, 680)
    connect(top_rise, '', top, '')
    height = get_or_create_node(material, nodes, 'MB_HEIGHT_MASK', ue.MaterialExpressionMultiply, -760, 560)
    connect(lip, '', height, 'A')
    connect(top, '', height, 'B')

    uv = get_or_create_node(material, nodes, 'MB_CORROSION_UV', ue.MaterialExpressionTextureCoordinate, -1480, 800)
    uv.set_editor_property('coordinate_index', 0)
    uv.set_editor_property('u_tiling', 1.0)
    uv.set_editor_property('v_tiling', 1.15)
    sample = get_or_create_node(material, nodes, 'MB_CORROSION_SAMPLE', ue.MaterialExpressionTextureSample, -1300, 800)
    sample.set_editor_property('texture', texture)
    sample.set_editor_property('sampler_type', ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    connect(uv, '', sample, 'UVs')
    soft = get_or_create_node(material, nodes, 'MB_CORROSION_SOFT', ue.MaterialExpressionSmoothStep, -1080, 800)
    soft.set_editor_property('const_min', values['texture_threshold_min'])
    soft.set_editor_property('const_max', values['texture_threshold_max'])
    connect(sample, 'R', soft, 'Value')
    islands = get_or_create_node(material, nodes, 'MB_CORROSION_ISLANDS', ue.MaterialExpressionMultiply, -880, 800)
    connect(soft, '', islands, 'A')
    connect(height, '', islands, 'B')
    mask = get_or_create_node(material, nodes, 'MB_CORROSION_MASK', ue.MaterialExpressionMultiply, -700, 800)
    connect(islands, '', mask, 'A')
    connect(coverage, '', mask, 'B')

    base = get_or_create_node(material, nodes, 'MB_BASE_LERP', ue.MaterialExpressionLinearInterpolate, -480, 220)
    connect(clean, '', base, 'A')
    connect(patina, '', base, 'B')
    connect(mask, '', base, 'Alpha')

    lip_gloss = get_or_create_node(material, nodes, 'MB_LIP_GLOSS', ue.MaterialExpressionOneMinus, -700, 440)
    connect(lip, '', lip_gloss, '')
    clean_rough = get_or_create_node(material, nodes, 'MB_CLEAN_ROUGH', ue.MaterialExpressionLinearInterpolate, -480, 380)
    connect(rough_clean, '', clean_rough, 'A')
    connect(rough_lip, '', clean_rough, 'B')
    connect(lip_gloss, '', clean_rough, 'Alpha')
    rough = get_or_create_node(material, nodes, 'MB_ROUGH_LERP', ue.MaterialExpressionLinearInterpolate, -250, 380)
    connect(clean_rough, '', rough, 'A')
    connect(rough_patina, '', rough, 'B')
    connect(mask, '', rough, 'Alpha')
    metal = get_or_create_node(material, nodes, 'MB_METAL_LERP', ue.MaterialExpressionLinearInterpolate, -250, 500)
    connect(metal_clean, '', metal, 'A')
    connect(metal_patina, '', metal, 'B')
    connect(mask, '', metal, 'Alpha')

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
    require(not errors, f'{material.get_path_name()} compile errors: ' + '; '.join(str(e) for e in errors))
    require(ASSET.save_loaded_asset(material, False), 'Cannot save ' + material.get_path_name())
    ue.log('ASH_MORNING_BELL_BRONZE_WEATHERED ' + material.get_path_name() + ' native-nodes-only')


def apply_constants(material, kind):
    base_color, roughness, metallic, specular = MATERIAL_SPECS[kind]
    material.modify()
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('two_sided', False)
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
    require(not errors, f'{material.get_path_name()} compile errors: ' + '; '.join(str(e) for e in errors))
    require(ASSET.save_loaded_asset(material, False), 'Cannot save ' + material.get_path_name())
    ue.log('ASH_MORNING_BELL_MATERIAL_FIXED ' + material.get_path_name() + ' kind=' + kind)


def material_kind(name):
    for _, (asset_name, kind) in MATERIAL_ASSETS.items():
        if name == asset_name or name.endswith(asset_name):
            return kind
    suffix = name.removeprefix('M_').removeprefix('AshMorningBell_').lower()
    if suffix in MATERIAL_SPECS:
        return suffix
    return None


def repair_all_morning_bell_materials(texture):
    repaired = []
    paths = ASSET.list_assets(ROOT, recursive=True, include_folder=False)
    for path in paths:
        name = path.rsplit('/', 1)[-1].split('.')[0]
        if 'AshMorningBell_' not in name:
            continue
        kind = material_kind(name)
        if kind is None:
            continue
        loaded = ASSET.load_asset(path)
        if isinstance(loaded, ue.Material):
            if kind == 'bronze':
                apply_weathered_bronze(loaded, texture)
            else:
                apply_constants(loaded, kind)
            repaired.append(path)
    require(repaired, 'No AshMorningBell materials found under ' + ROOT)
    return repaired


def assign_final_materials():
    materials = {source: ASSET.load_asset(f'{MATERIAL_DIR}/{asset}')
                for source, (asset, _) in MATERIAL_ASSETS.items()}
    for source, mat in materials.items():
        require(isinstance(mat, ue.Material), f'Missing final material for {source}')
    for entry in SPEC['assets']:
        mesh_path = f"{MESH_DIR}/{entry['name']}"
        mesh = ASSET.load_asset(mesh_path)
        require(isinstance(mesh, ue.StaticMesh), 'Missing mesh ' + mesh_path)
        require(len(mesh.static_materials) == len(entry['materialSlots']),
                f"{entry['name']}: slot count changed")
        mesh.modify()
        for index, source in enumerate(entry['materialSlots']):
            mesh.set_material(index, materials[source])
        require(ASSET.save_loaded_asset(mesh, False), 'Cannot save ' + mesh_path)
    return materials


def remove_redundant_materials(protected):
    protected_names = {path.rsplit('/', 1)[-1].split('.')[0] for path in protected}
    # Remove the Interchange sidecar folder only after every mesh slot points at
    # the final Materials/M_AshMorningBell_* assets.
    sidecar = ROOT + '/AshMorningBell'
    if ASSET.does_directory_exist(sidecar):
        if ASSET.delete_directory(sidecar):
            ue.log('ASH_MORNING_BELL_MATERIAL_SIDECAR_REMOVED ' + sidecar)
        else:
            ue.log_warning('ASH_MORNING_BELL_MATERIAL_SIDECAR_REMOVE_FAILED ' + sidecar)

    for path in list(ASSET.list_assets(MATERIAL_DIR, recursive=False, include_folder=False)):
        name = path.rsplit('/', 1)[-1].split('.')[0]
        if name in protected_names:
            continue
        if 'AshMorningBell_' in name:
            if ASSET.delete_asset(path):
                ue.log('ASH_MORNING_BELL_MATERIAL_REDUNDANT_REMOVED ' + path)
            else:
                ue.log_warning('ASH_MORNING_BELL_MATERIAL_REDUNDANT_REMOVE_FAILED ' + path)


def verify_final_slots():
    final_names = {asset for asset, _ in MATERIAL_ASSETS.values()}
    for entry in SPEC['assets']:
        mesh = ASSET.load_asset(f"{MESH_DIR}/{entry['name']}")
        require(isinstance(mesh, ue.StaticMesh), 'Missing mesh ' + entry['name'])
        names = {slot.material_interface.get_name() for slot in mesh.static_materials if slot.material_interface}
        require(names == final_names.intersection(names) and names,
                f"{entry['name']}: unexpected material slots {sorted(names)}")
        for slot in mesh.static_materials:
            require(slot.material_interface is not None, f"{entry['name']}: empty material slot")
            require(slot.material_interface.get_name() in final_names,
                    f"{entry['name']}: non-final slot {slot.material_interface.get_name()}")


def main():
    texture = ensure_corrosion_texture()
    repaired = repair_all_morning_bell_materials(texture)
    final = assign_final_materials()
    protected = [mat.get_path_name().split('.')[0] for mat in final.values()]
    remove_redundant_materials(protected)
    verify_final_slots()
    ue.log(f'ASH_MORNING_BELL_MATERIAL_REPAIR_OK repaired={len(repaired)} final={len(final)}')


if __name__ == '__main__':
    main()
