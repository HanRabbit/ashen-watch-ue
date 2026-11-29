"""Import the independent AshYard source art without building the game module.

Run inside UnrealEditor-Cmd from a temporary no-module project:
  UnrealEditor-Cmd Temp.uproject -run=pythonscript -script=Tools/ue/import_ash_yard.py

The script only writes /Game/ThreePlayable/Yard. Source texture packages at
/Game/Textures/brown_mud_leaves_01 are copied into the temporary project by the
wrapper and deliberately remain references to the project's existing scans.
"""
from __future__ import annotations

import json
import math
import os
from pathlib import Path

import unreal as ue

ROOT = '/Game/ThreePlayable/Yard'
STATIC_DEST = ROOT + '/StaticMeshes'
MAT_DEST = ROOT + '/Materials'
TEX_DEST = ROOT + '/Textures'
MUD_TEXTURE_DIR = '/Game/Textures/brown_mud_leaves_01'

ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()

PAYLOAD = None
MATERIALS = {}


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def source_dir() -> Path:
    value = os.environ.get('ASH_YARD_SOURCE')
    require(value, 'ASH_YARD_SOURCE is not set')
    path = Path(value).resolve()
    require(path.is_dir(), f'Missing AshYard source directory: {path}')
    return path


def package_path(asset) -> str:
    return asset.get_path_name().split('.')[0]


def expression(material, cls, x: int, y: int, **properties):
    node = MEL.create_material_expression(material, cls, x, y)
    require(node is not None, f'Cannot create {cls.__name__}')
    for name, value in properties.items():
        node.set_editor_property(name, value)
    return node


def input_names(node):
    try:
        return [str(name) for name in MEL.get_material_expression_input_names(node)]
    except Exception:
        return []


def output_names(node):
    try:
        return [str(name) for name in MEL.get_material_expression_output_names(node)]
    except Exception:
        return []


def connect(source, output: str, target, input_name: str):
    source_candidates = [output]
    for candidate in ('', 'RGB', 'RGBA', 'XYZ', 'R', 'G', 'B', 'A', 'None'):
        if candidate not in source_candidates:
            source_candidates.append(candidate)
    source_candidates += [name for name in output_names(source) if name not in source_candidates]
    target_candidates = [input_name]
    for candidate in ('', 'None', 'Input', 'UVs', 'Coordinates', 'A', 'B', 'Alpha'):
        if candidate not in target_candidates:
            target_candidates.append(candidate)
    target_candidates += [name for name in input_names(target) if name not in target_candidates]
    for src in source_candidates:
        for dst in target_candidates:
            try:
                if MEL.connect_material_expressions(source, src, target, dst):
                    return
            except Exception:
                continue
    raise RuntimeError(f'Cannot connect {source.get_class().get_name()}:{output_names(source)} -> '
                       f'{target.get_class().get_name()}:{input_names(target)}')


def connect_property(source, output: str, prop):
    candidates = [output, '', 'RGB', 'RGBA', 'R', 'G', 'B', 'A']
    seen = set()
    for candidate in candidates:
        if candidate in seen:
            continue
        seen.add(candidate)
        try:
            if MEL.connect_material_property(source, candidate, prop):
                return
        except Exception:
            continue
    raise RuntimeError(f'Cannot connect {source.get_class().get_name()} to {prop}')


def create_material(name: str):
    path = f'{MAT_DEST}/{name}'
    if ASSET.does_asset_exist(path):
        require(ASSET.delete_asset(path), f'Cannot replace {path}')
    material = ASSET_TOOLS.create_asset(name, MAT_DEST, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), f'Cannot create {path}')
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('two_sided', False)
    return material


def finish_material(material, name: str, base, normal, roughness, ao=None, metallic=None, opacity_mask=None):
    require(base is not None and normal is not None and roughness is not None, f'{name}: incomplete shader')
    connect_property(base, 'RGB', ue.MaterialProperty.MP_BASE_COLOR)
    connect_property(normal, 'RGB', ue.MaterialProperty.MP_NORMAL)
    connect_property(roughness, '', ue.MaterialProperty.MP_ROUGHNESS)
    if ao is not None:
        connect_property(ao, 'R', ue.MaterialProperty.MP_AMBIENT_OCCLUSION)
    if metallic is not None:
        connect_property(metallic, '', ue.MaterialProperty.MP_METALLIC)
    if opacity_mask is not None:
        connect_property(opacity_mask, '', ue.MaterialProperty.MP_OPACITY_MASK)
    errors = MEL.recompile_material(material)
    require(not errors, f'{name}: material compile errors: ' + '; '.join(str(e) for e in errors))
    require(ASSET.save_loaded_asset(material, False), f'Cannot save {name}')
    ue.log(f'ASH_YARD_MATERIAL {name} {package_path(material)}')


def world_uv(material, tiling_cm: float):
    world = expression(material, ue.MaterialExpressionWorldPosition, -1150, 0)
    mask = expression(material, ue.MaterialExpressionComponentMask, -950, 0)
    mask.set_editor_property('r', True)
    mask.set_editor_property('g', True)
    mask.set_editor_property('b', False)
    mask.set_editor_property('a', False)
    scale = expression(material, ue.MaterialExpressionScalarParameter, -950, 160,
                       parameter_name='TilingCm', default_value=tiling_cm)
    divide = expression(material, ue.MaterialExpressionDivide, -760, 40)
    connect(world, '', mask, '')
    connect(mask, '', divide, 'A')
    connect(scale, '', divide, 'B')
    return divide


def texture_sample(material, texture, parameter: str, uv, x: int, y: int, color=True, sampler_type=None):
    node = expression(material, ue.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property('parameter_name', parameter)
    node.set_editor_property('texture', texture)
    node.set_editor_property(
        'sampler_type',
        sampler_type or (
            ue.MaterialSamplerType.SAMPLERTYPE_MASKS if parameter == 'ARM' else
            ue.MaterialSamplerType.SAMPLERTYPE_COLOR if color else ue.MaterialSamplerType.SAMPLERTYPE_NORMAL))
    connect(uv, '', node, 'UVs')
    return node


def scalar(material, value: float, x: int, y: int):
    return expression(material, ue.MaterialExpressionConstant, x, y, r=float(value))


def vector(material, color, x: int, y: int):
    return expression(material, ue.MaterialExpressionConstant3Vector, x, y,
                      constant=ue.LinearColor(float(color[0]), float(color[1]), float(color[2]), 1.0))


def mul(material, a, b, x: int, y: int):
    node = expression(material, ue.MaterialExpressionMultiply, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    return node


def channel(material, node, component, x, y):
    mask = expression(material, ue.MaterialExpressionComponentMask, x, y)
    for ch in 'rgba':
        mask.set_editor_property(ch, ch == component)
    connect(node, 'RGB', mask, '')
    return mask


def add(material, a, b, x: int, y: int):
    node = expression(material, ue.MaterialExpressionAdd, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    return node


def sub(material, a, b, x: int, y: int):
    node = expression(material, ue.MaterialExpressionSubtract, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    return node


def lerp(material, a, b, alpha, x: int, y: int):
    node = expression(material, ue.MaterialExpressionLinearInterpolate, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    connect(alpha, '', node, 'Alpha')
    return node

def custom(material, code: str, pins, output_type, x: int, y: int):
    node = expression(material, ue.MaterialExpressionCustom, x, y)
    inputs = []
    for name, _, _ in pins:
        pin = ue.CustomInput()
        pin.set_editor_property('input_name', name)
        inputs.append(pin)
    node.set_editor_property('inputs', inputs)
    node.set_editor_property('code', code)
    node.set_editor_property('output_type', output_type)
    for name, source, output in pins:
        connect(source, output, node, name)
    return node


def court_uv(material, x: int, y: int):
    world = expression(material, ue.MaterialExpressionWorldPosition, x, y)
    return custom(
        material,
        'return float2((W.x + 1050.0) / 2100.0, -W.y / 2900.0);',
        [('W', world, '')], ue.CustomMaterialOutputType.CMOT_FLOAT2, x + 250, y)


def material_function_call(material, path: str, x: int, y: int):
    function = ue.load_asset(path)
    require(isinstance(function, ue.MaterialFunction), f'Missing material function {path}')
    node = expression(material, ue.MaterialExpressionMaterialFunctionCall, x, y)
    node.set_editor_property('material_function', function)
    return node


def ensure_source_textures():
    required = ('T_brown_mud_leaves_01_diff', 'T_brown_mud_leaves_01_nor', 'T_brown_mud_leaves_01_arm')
    textures = {}
    for name in required:
        path = f'{MUD_TEXTURE_DIR}/{name}'
        require(ASSET.does_asset_exist(path), f'Missing copied source texture {path}')
        texture = ue.load_asset(path)
        require(isinstance(texture, ue.Texture2D), f'{path} is not Texture2D')
        textures[name] = texture
    return textures


def make_mud_material(textures, coverage):
    material = create_material('M_AshYardMud')
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_MASKED)
    material.set_editor_property('opacity_mask_clip_value', 0.3333)
    uv = world_uv(material, 200.0)
    diff = texture_sample(material, textures['T_brown_mud_leaves_01_diff'], 'BaseColor', uv, -520, -300)
    nor = texture_sample(material, textures['T_brown_mud_leaves_01_nor'], 'Normal', uv, -520, -80, False)
    arm = texture_sample(material, textures['T_brown_mud_leaves_01_arm'], 'ARM', uv, -520, 150)
    control_uv = court_uv(material, -1250, 730)
    control = texture_sample(
        material, coverage, 'MudCoverage', control_uv, -930, 680, False,
        ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    tint = expression(material, ue.MaterialExpressionVectorParameter, -520, -520,
                      parameter_name='Tint', default_value=ue.LinearColor(0.50, 0.39, 0.27, 1.0))
    base = custom(
        material,
        '''float3 c = A.rgb * T.rgb;
float l = dot(c, float3(.28, .55, .17));
float green = saturate((c.g - max(c.r, c.b)) * 4.0);
float3 earth = l * float3(.76, .61, .45);
return lerp(c, earth, .26 + .18 * green);''',
        [('A', diff, 'RGB'), ('T', tint, '')],
        ue.CustomMaterialOutputType.CMOT_FLOAT3, -250, -390)
    wet_color = vector(material, (0.44, 0.34, 0.25), -250, -230)
    wet_base = mul(material, base, wet_color, -80, -340)
    cover = channel(material, control, 'r', -660, 820)
    wet = channel(material, control, 'g', -390, 820)
    rut = channel(material, control, 'b', -390, 1000)
    wet_amount = mul(material, wet, scalar(material, 0.48, -250, -100), -80, -190)
    wet_mix = lerp(material, base, wet_base, wet_amount, 100, -330)
    incision_amount = mul(material, rut, scalar(material, 0.27, -60, 50), 120, 20)
    incision_factor = sub(material, scalar(material, 1.0, -60, 150), incision_amount, 290, 20)
    final_base = mul(material, wet_mix, incision_factor, 480, -190)

    rough_tex = mul(material, channel(material, arm, 'g', -360, 290), expression(material, ue.MaterialExpressionScalarParameter, -250, 470,
                                                parameter_name='RoughnessScale', default_value=0.96),
                    60, 430)
    wet_rough_a = mul(material, wet, scalar(material, 0.34, -70, 610), 120, 560)
    wet_rough_b = mul(material, rut, scalar(material, 0.12, -70, 710), 120, 660)
    wet_rough = sub(material, sub(material, scalar(material, 0.91, -70, 810), wet_rough_a, 280, 600), wet_rough_b, 460, 650)
    rough_mix = lerp(material, rough_tex, wet_rough, cover, 650, 550)
    rough = expression(material, ue.MaterialExpressionClamp, 850, 590,
                       min_default=0.04, max_default=1.0)
    connect(rough_mix, '', rough, '')

    # R is the contact-clipped Web coverage field sampled per pixel. The
    # TemporalAA dither turns the 4 cm survey into a soft, stable margin instead
    # of exposing the support mesh's triangle edges. Masked (not translucent)
    # keeps the yard in the deferred GBuffer so footprint decals still land.
    edge = custom(material, 'return smoothstep(.32, .48, A);', [('A', cover, '')],
                  ue.CustomMaterialOutputType.CMOT_FLOAT1, 650, 900)
    dither = material_function_call(
        material, '/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA.DitherTemporalAA', 850, 930)
    connect(edge, '', dither, 'Alpha')
    finish_material(material, 'M_AshYardMud', final_base, nor, rough, arm,
                    scalar(material, 0.0, 850, 800), opacity_mask=dither)
    MATERIALS['M_AshYardMud'] = material


def make_drain_stone(textures):
    material = create_material('M_AshYardDrainStone')
    uv = world_uv(material, 95.0)
    diff = texture_sample(material, textures['T_brown_mud_leaves_01_diff'], 'BaseColor', uv, -520, -250)
    nor = texture_sample(material, textures['T_brown_mud_leaves_01_nor'], 'Normal', uv, -520, 0, False)
    arm = texture_sample(material, textures['T_brown_mud_leaves_01_arm'], 'ARM', uv, -520, 230)
    tint = expression(material, ue.MaterialExpressionVectorParameter, -520, -450,
                      parameter_name='Tint', default_value=ue.LinearColor(0.34, 0.35, 0.34, 1.0))
    base = mul(material, diff, tint, -220, -340)
    rough = mul(material, channel(material, arm, 'g', -360, 230), scalar(material, 1.08, -240, 330), 20, 300)
    finish_material(material, 'M_AshYardDrainStone', base, nor, rough, arm, scalar(material, 0.0, 220, 430))
    MATERIALS['M_AshYardDrainStone'] = material


def make_constant_material(name, color, roughness, metallic):
    material = create_material(name)
    base = expression(material, ue.MaterialExpressionVectorParameter, -300, -150,
                      parameter_name='Tint', default_value=ue.LinearColor(color[0], color[1], color[2], 1.0))
    normal = expression(material, ue.MaterialExpressionConstant3Vector, -300, 100,
                        constant=ue.LinearColor(0.5, 0.5, 1.0, 1.0))
    rough = expression(material, ue.MaterialExpressionScalarParameter, -300, 280,
                       parameter_name='Roughness', default_value=roughness)
    metal = expression(material, ue.MaterialExpressionScalarParameter, -300, 430,
                       parameter_name='Metallic', default_value=metallic)
    finish_material(material, name, base, normal, rough, None, metal)
    MATERIALS[name] = material


def make_footprint_material(mask, normal):
    material = create_material('M_AshYardFootprint')
    material.set_editor_property('material_domain', ue.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)

    uv = expression(material, ue.MaterialExpressionTextureCoordinate, -760, -80)
    mask_node = expression(material, ue.MaterialExpressionTextureSampleParameter2D, -540, -260)
    mask_node.set_editor_property('parameter_name', 'FootprintMask')
    mask_node.set_editor_property('texture', mask)
    mask_node.set_editor_property('sampler_type', ue.MaterialSamplerType.SAMPLERTYPE_COLOR)
    connect(uv, '', mask_node, 'UVs')
    normal_node = expression(material, ue.MaterialExpressionTextureSampleParameter2D, -540, 0)
    normal_node.set_editor_property('parameter_name', 'FootprintNormal')
    normal_node.set_editor_property('texture', normal)
    normal_node.set_editor_property('sampler_type', ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    connect(uv, '', normal_node, 'UVs')

    tint = expression(material, ue.MaterialExpressionVectorParameter, -540, -500,
                      parameter_name='FootprintTint', default_value=ue.LinearColor(0.42, 0.31, 0.22, 1.0))
    base = mul(material, mask_node, tint, -280, -350)
    opacity_scale = expression(material, ue.MaterialExpressionScalarParameter, -540, 230,
                               parameter_name='FootprintOpacity', default_value=1.0)
    opacity = mul(material, mask_node, opacity_scale, -280, 120)
    roughness = expression(material, ue.MaterialExpressionScalarParameter, -280, 360,
                           parameter_name='Roughness', default_value=0.92)
    connect_property(base, 'RGB', ue.MaterialProperty.MP_BASE_COLOR)
    connect_property(normal_node, 'RGB', ue.MaterialProperty.MP_NORMAL)
    connect_property(opacity, 'A', ue.MaterialProperty.MP_OPACITY)
    connect_property(roughness, '', ue.MaterialProperty.MP_ROUGHNESS)
    errors = MEL.recompile_material(material)
    require(not errors, 'M_AshYardFootprint: ' + '; '.join(str(e) for e in errors))
    require(ASSET.save_loaded_asset(material, False), 'Cannot save footprint material')
    MATERIALS['M_AshYardFootprint'] = material


def import_glb(source: Path):
    task = ue.AssetImportTask()
    task.filename = str(source / 'AshYardDetails.glb')
    task.destination_path = STATIC_DEST
    task.automated = True
    task.replace_existing = True
    task.save = True
    ASSET_TOOLS.import_asset_tasks([task])
    require(task.imported_object_paths, 'Interchange imported no AshYard meshes')
    ue.log('ASH_YARD_IMPORTED ' + ', '.join(str(path) for path in task.imported_object_paths))
    return list(task.imported_object_paths)


def normalize_meshes(imported_paths):
    result = {}
    for path in imported_paths:
        asset = ue.load_asset(str(path))
        if not isinstance(asset, ue.StaticMesh):
            continue
        name = asset.get_name()
        current = package_path(asset)
        target = f'{STATIC_DEST}/{name}'
        if current != target:
            if ASSET.does_asset_exist(target):
                require(ASSET.delete_asset(target), f'Cannot replace {target}')
            require(ASSET.rename_asset(current, target), f'Cannot rename {current} to {target}')
            asset = ue.load_asset(target)
        result[name] = asset
    required = ('SM_AshYardMud', 'SM_AshYardDrainIron', 'SM_AshYardDrainStone', 'SM_AshYardDrainBed')
    require(all(name in result for name in required), f'Imported mesh names: {sorted(result)}')
    return result


def expected_bounds(data):
    pts = [(p['x'] * 100.0, p['z'] * 100.0, p['y'] * 100.0) for p in data['vertices']]
    lower = [min(p[i] for p in pts) for i in range(3)]
    upper = [max(p[i] for p in pts) for i in range(3)]
    return lower, upper


def configure_meshes(meshes):
    material_names = {
        'SM_AshYardMud': 'M_AshYardMud',
        'SM_AshYardDrainIron': 'M_AshYardDrainIron',
        'SM_AshYardDrainStone': 'M_AshYardDrainStone',
        'SM_AshYardDrainBed': 'M_AshYardDrainBed',
    }
    payload_meshes = {
        'SM_AshYardMud': PAYLOAD['mud'],
        'SM_AshYardDrainIron': PAYLOAD['drain']['AshYardDrainIron'],
        'SM_AshYardDrainStone': PAYLOAD['drain']['AshYardDrainStone'],
        'SM_AshYardDrainBed': PAYLOAD['drain']['AshYardDrainBed'],
    }
    for name, mesh in meshes.items():
        settings = mesh.get_editor_property('nanite_settings').copy()
        settings.enabled = False
        mesh.set_editor_property('nanite_settings', settings)
        mesh.set_editor_property('lod_for_collision', 0)
        mesh.set_material(0, MATERIALS[material_names[name]])
        require(mesh.get_material(0) == MATERIALS[material_names[name]], f'Cannot assign material to {name}')
        expected_tris = len(payload_meshes[name]['indices']) // 3
        actual_tris = mesh.get_num_triangles(0)
        require(actual_tris == expected_tris, f'{name}: {actual_tris} LOD0 tris != {expected_tris}')
        lower, upper = expected_bounds(payload_meshes[name])
        bounds = mesh.get_bounding_box()
        actual_lower = [bounds.min.x, bounds.min.y, bounds.min.z]
        actual_upper = [bounds.max.x, bounds.max.y, bounds.max.z]
        drift = max(abs(a - b) for a, b in zip(actual_lower + actual_upper, lower + upper))
        require(drift < 0.6, f'{name}: bounds drift {drift:.4f} cm')
        require(ASSET.save_loaded_asset(mesh, False), f'Cannot save {name}')
        ue.log(f'ASH_YARD_MESH {name} tris={actual_tris} bounds_drift_cm={drift:.5f}')


def create_textures(source: Path):
    def import_one(filename: str, name: str, srgb: bool, compression):
        path = f'{TEX_DEST}/{name}'
        if ASSET.does_asset_exist(path):
            require(ASSET.delete_asset(path), f'Cannot replace {path}')
        task = ue.AssetImportTask()
        task.filename = str(source / filename)
        task.destination_path = TEX_DEST
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = True
        ASSET_TOOLS.import_asset_tasks([task])
        require(task.imported_object_paths, f'Cannot import {filename}')
        texture = ue.load_asset(path)
        require(isinstance(texture, ue.Texture2D), f'{name} did not import as Texture2D')
        texture.set_editor_property('srgb', srgb)
        texture.set_editor_property('never_stream', True)
        texture.set_editor_property('compression_settings', compression)
        texture.set_editor_property('lod_group', ue.TextureGroup.TEXTUREGROUP_WORLD)
        require(ASSET.save_loaded_asset(texture, False), f'Cannot save {name}')
        return texture

    return {
        'mask': import_one('footprint_mask.png', 'T_AshYardFootprintMask', True, ue.TextureCompressionSettings.TC_DEFAULT),
        'normal': import_one('footprint_normal.png', 'T_AshYardFootprintNormal', False, ue.TextureCompressionSettings.TC_NORMALMAP),
        'coverage': import_one('mud_coverage.png', 'T_AshYardMudCoverage', False, ue.TextureCompressionSettings.TC_DEFAULT),
    }


def verify(payload, meshes, textures):
    required = [
        MAT_DEST + '/M_AshYardMud', MAT_DEST + '/M_AshYardDrainIron',
        MAT_DEST + '/M_AshYardDrainStone', MAT_DEST + '/M_AshYardDrainBed',
        MAT_DEST + '/M_AshYardFootprint', TEX_DEST + '/T_AshYardFootprintMask',
        TEX_DEST + '/T_AshYardFootprintNormal', TEX_DEST + '/T_AshYardMudCoverage',
    ]
    for path in required:
        require(ASSET.does_asset_exist(path), f'Missing imported asset {path}')
    for name, mesh in meshes.items():
        require(mesh.get_num_triangles(0) > 0 and mesh.get_material(0) is not None, f'{name}: empty mesh/material')
    mask = textures['mask']
    require(mask.get_editor_property('srgb'), 'Footprint mask must be sRGB')
    normal = textures['normal']
    require(not normal.get_editor_property('srgb'), 'Footprint normal must be linear')
    coverage = textures['coverage']
    require(not coverage.get_editor_property('srgb'), 'Mud coverage must be linear')
    mud_material = ue.load_asset(MAT_DEST + '/M_AshYardMud')
    require(mud_material.get_editor_property('blend_mode') == ue.BlendMode.BLEND_MASKED,
            'Mud must stay masked so footprint decals reach the GBuffer')
    meta = payload['stats']['mudCoverageTexture']
    require(coverage.blueprint_get_size_x() == meta['width']
            and coverage.blueprint_get_size_y() == meta['height'], 'Mud coverage texture size drift')
    ue.log(f'ASH_YARD_VERIFY_OK mud_support_tris={meshes["SM_AshYardMud"].get_num_triangles(0)} '
           f'mud_contact_texels={payload["stats"]["contactMask"]["hitTexels"]} '
           f'mud_coverage={meta["width"]}x{meta["height"]} mud_masked=1')


def main():
    global PAYLOAD
    source = source_dir()
    PAYLOAD = json.loads((source / 'ash_yard_meshes.json').read_text())
    require((source / 'AshYardDetails.glb').is_file(), 'Missing AshYardDetails.glb')
    require((source / 'footprint_mask.png').is_file(), 'Missing footprint_mask.png')
    require((source / 'footprint_normal.png').is_file(), 'Missing footprint_normal.png')
    require((source / 'mud_coverage.png').is_file(), 'Missing mud_coverage.png')
    for folder in (ROOT, STATIC_DEST, MAT_DEST, TEX_DEST):
        if not ASSET.does_directory_exist(folder):
            require(ASSET.make_directory(folder), f'Cannot create {folder}')

    textures = ensure_source_textures()
    imported = import_glb(source)
    meshes = normalize_meshes(imported)
    footprint_textures = create_textures(source)

    make_mud_material(textures, footprint_textures['coverage'])
    make_drain_stone(textures)
    make_constant_material('M_AshYardDrainIron', (0.085, 0.074, 0.060), 0.54, 0.72)
    make_constant_material('M_AshYardDrainBed', (0.032, 0.029, 0.024), 0.97, 0.0)
    make_footprint_material(footprint_textures['mask'], footprint_textures['normal'])

    configure_meshes(meshes)
    for asset in list(meshes.values()) + list(MATERIALS.values()) + list(footprint_textures.values()):
        require(ASSET.save_loaded_asset(asset, False), f'Cannot save {asset.get_path_name()}')
    verify(PAYLOAD, meshes, footprint_textures)
    ue.log('ASH_YARD_IMPORT_OK')


if __name__ == '__main__':
    main()
