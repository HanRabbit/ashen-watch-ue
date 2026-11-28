"""Build scene-scoped courtyard/near-building surface materials for ThreePlayable.

Run from the project command line:
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/ue/build_three_playable_scene_surfaces.py \
    -unattended -NullRHI -NoSound -NoSourceControl

The pass writes only generated material/texture assets under
/Game/ThreePlayable/Scene. It never loads/saves a map, never edits
/Game/ThreeOriginal, and never rewrites an authored texture package.

Why this exists:
  * the imported Web GLBs embed many 128-1024 px images; nearby 2K/4K CC0
    scans already exist in the project and sibling Web source tree;
  * authored UV islands vary from roughly 0.3 m to 11.8 m per texture repeat,
    so replacing an image without rescaling produces oversized slabs or
    microscopic roof tiles;
  * rotating a normal-mapped UV without rotating the sampled tangent-space
    normal back by the inverse angle bends the light response.

The generator therefore keeps every mesh/material binding key, upgrades the
surface to a real scan, measures each GLB primitive's physical UV density,
rescales to a metre-based repeat target, rotates the diffuse/ARM UV and applies
the inverse tangent-space rotation to the normal. A second scaled sample plus
multi-octave world noise breaks tiling; low-height world noise adds unique damp
and dirt wear without touching lights, fog, maps, or gameplay.
"""
from __future__ import annotations

import hashlib
import json
import struct
from pathlib import Path
from typing import Any

import unreal as ue

ROOT = '/Game/ThreePlayable/Scene/Materials'
TEXTURE_ROOT = '/Game/ThreePlayable/Scene/Textures/Cinematic'
AO_MASTER_NAME = 'M_AW_SceneSurface_AO'
NO_AO_MASTER_NAME = 'M_AW_SceneSurface_NoAO'

ASSET = ue.EditorAssetLibrary
MEL = ue.MaterialEditingLibrary
ASSET_TOOLS = ue.AssetToolsHelpers.get_asset_tools()
PROJECT = Path(ue.Paths.project_dir()).resolve()
SOURCE_ART = PROJECT / 'SourceArt' / 'three'
STAGED_SCANS = PROJECT / 'SourceArt' / 'cinematic_surfaces'
STAGED_MANIFEST = STAGED_SCANS / 'manifest.json'

# mode=existing references the already imported 2K/4K project scans.
# mode=source imports only the scene-scoped copies staged by
# Tools/cinematic_surfaces/prepare_textures.py. Existing Content/Textures assets
# are never rewritten.
SCAN_SETS: dict[str, dict[str, Any]] = {
    'castle_wall': {
        'mode': 'existing',
        'textures': {
            'base': '/Game/Textures/castle_wall_varriation/T_castle_wall_varriation_diff',
            'normal': '/Game/Textures/castle_wall_varriation/T_castle_wall_varriation_nor',
            'arm': '/Game/Textures/castle_wall_varriation/T_castle_wall_varriation_arm',
        },
    },
    'monastery_floor': {
        'mode': 'existing',
        'textures': {
            'base': '/Game/Textures/monastery_stone_floor/T_monastery_stone_floor_diff',
            'normal': '/Game/Textures/monastery_stone_floor/T_monastery_stone_floor_nor',
            'arm': '/Game/Textures/monastery_stone_floor/T_monastery_stone_floor_arm',
        },
    },
    'medieval_wood': {
        'mode': 'existing',
        'textures': {
            'base': '/Game/Textures/medieval_wood/T_medieval_wood_diff',
            'normal': '/Game/Textures/medieval_wood/T_medieval_wood_nor',
            'arm': '/Game/Textures/medieval_wood/T_medieval_wood_arm',
        },
    },
    'roof_slates': {
        'mode': 'existing',
        'textures': {
            'base': '/Game/Textures/roof_slates_02/T_roof_slates_02_diff',
            'normal': '/Game/Textures/roof_slates_02/T_roof_slates_02_nor',
            'arm': '/Game/Textures/roof_slates_02/T_roof_slates_02_arm',
        },
    },
    'mud_leaves': {
        'mode': 'existing',
        'textures': {
            'base': '/Game/Textures/brown_mud_leaves_01/T_brown_mud_leaves_01_diff',
            'normal': '/Game/Textures/brown_mud_leaves_01/T_brown_mud_leaves_01_nor',
            'arm': '/Game/Textures/brown_mud_leaves_01/T_brown_mud_leaves_01_arm',
        },
    },
    'medieval_blocks': {
        'mode': 'source',
        'source_scan': 'medieval_blocks_03',
        'asset_scan': 'medieval_blocks_03',
    },
    'stone_pavers': {
        'mode': 'source',
        'source_scan': 'stone_pavers',
        'asset_scan': 'stone_pavers',
    },
    'rustic_stone': {
        'mode': 'source',
        'source_scan': 'rustic_stone_wall_02',
        'asset_scan': 'rustic_stone_wall_02',
    },
    'cobblestone': {
        'mode': 'source',
        'source_scan': 'cobblestone_large_01',
        'asset_scan': 'cobblestone_large_01',
    },
    'worn_tile': {
        'mode': 'source',
        'source_scan': 'worn_tile_floor',
        'asset_scan': 'worn_tile_floor',
    },
    'weathered_planks': {
        'mode': 'source',
        'source_scan': 'weathered_planks',
        'asset_scan': 'weathered_planks',
    },
    'dirty_planks': {
        'mode': 'source',
        'source_scan': 'wood_planks_dirt',
        'asset_scan': 'wood_planks_dirt',
    },
    'grey_roof': {
        'mode': 'source',
        'source_scan': 'grey_roof_tiles',
        'asset_scan': 'grey_roof_tiles',
    },
}

# Values calibrated from the Web material families and the current UE capture.
# target_repeat_m is the physical width of one scan tile; UVScale is derived
# from each GLB primitive's measured metres-per-UV rather than hand-guessed.
GRADES: dict[str, dict[str, Any]] = {
    'rubble': {
        'desaturation': 0.64, 'tint': (0.88, 0.92, 0.98), 'macro_strength': 0.12,
        'macro_scale': 0.012, 'rough_min': 0.55, 'rough_max': 0.98,
        'ao_color_strength': 0.30, 'ao_strength': 0.90, 'specular': 0.34,
        'normal_scale': 1.25, 'target_repeat_m': 2.4, 'rotation_deg': 6.0,
        'detail_strength': 0.16, 'detail_normal_strength': 0.28, 'detail_uv_scale': 1.73,
        'wear_strength': 0.24, 'wear_scale': 0.018, 'wear_height': 72.0,
        'wet_roughness': 0.16, 'wear_tint': (0.62, 0.65, 0.58, 1.0),
    },
    'ashlar': {
        'desaturation': 0.72, 'tint': (0.68, 0.72, 0.80), 'macro_strength': 0.10,
        'macro_scale': 0.012, 'rough_min': 0.58, 'rough_max': 0.97,
        'ao_color_strength': 0.34, 'ao_strength': 1.00, 'specular': 0.34,
        'normal_scale': 0.95, 'target_repeat_m': 4.0, 'rotation_deg': 0.6,
        'detail_strength': 0.10, 'detail_normal_strength': 0.16, 'detail_uv_scale': 1.61,
        'wear_strength': 0.18, 'wear_scale': 0.015, 'wear_height': 82.0,
        'wet_roughness': 0.12, 'wear_tint': (0.68, 0.71, 0.65, 1.0),
    },
    'trim': {
        'desaturation': 0.60, 'tint': (0.96, 0.99, 1.04), 'macro_strength': 0.08,
        'macro_scale': 0.014, 'rough_min': 0.55, 'rough_max': 0.97,
        'ao_color_strength': 0.28, 'ao_strength': 0.90, 'specular': 0.36,
        'normal_scale': 0.85, 'target_repeat_m': 2.0, 'rotation_deg': 1.0,
        'detail_strength': 0.11, 'detail_normal_strength': 0.20, 'detail_uv_scale': 1.83,
        'wear_strength': 0.20, 'wear_scale': 0.018, 'wear_height': 76.0,
        'wet_roughness': 0.14, 'wear_tint': (0.70, 0.73, 0.69, 1.0),
    },
    'rough': {
        'desaturation': 0.55, 'tint': (0.70, 0.74, 0.82), 'macro_strength': 0.14,
        'macro_scale': 0.010, 'rough_min': 0.55, 'rough_max': 0.98,
        'ao_color_strength': 0.38, 'ao_strength': 1.00, 'specular': 0.32,
        'normal_scale': 1.20, 'target_repeat_m': 2.0, 'rotation_deg': 7.0,
        'detail_strength': 0.17, 'detail_normal_strength': 0.30, 'detail_uv_scale': 1.69,
        'wear_strength': 0.28, 'wear_scale': 0.017, 'wear_height': 88.0,
        'wet_roughness': 0.18, 'wear_tint': (0.58, 0.62, 0.56, 1.0),
    },
    'cobble': {
        'desaturation': 0.72, 'tint': (0.78, 0.82, 0.88), 'macro_strength': 0.12,
        'macro_scale': 0.012, 'rough_min': 0.50, 'rough_max': 0.98,
        'ao_color_strength': 0.32, 'ao_strength': 0.95, 'specular': 0.32,
        'normal_scale': 1.00, 'target_repeat_m': 1.6, 'rotation_deg': 5.0,
        'detail_strength': 0.14, 'detail_normal_strength': 0.24, 'detail_uv_scale': 1.79,
        'wear_strength': 0.26, 'wear_scale': 0.019, 'wear_height': 48.0,
        'wet_roughness': 0.20, 'wear_tint': (0.62, 0.65, 0.61, 1.0),
    },
    'earth': {
        'desaturation': 0.35, 'tint': (0.55, 0.50, 0.44), 'macro_strength': 0.12,
        'macro_scale': 0.008, 'rough_min': 0.72, 'rough_max': 0.98,
        'ao_color_strength': 0.28, 'ao_strength': 0.90, 'specular': 0.18,
        'normal_scale': 1.00, 'target_repeat_m': 1.3, 'rotation_deg': 8.0,
        'detail_strength': 0.14, 'detail_normal_strength': 0.20, 'detail_uv_scale': 1.57,
        'wear_strength': 0.30, 'wear_scale': 0.020, 'wear_height': 35.0,
        'wet_roughness': 0.18, 'wear_tint': (0.52, 0.54, 0.43, 1.0),
    },
    'flag': {
        'desaturation': 0.58, 'tint': (1.06, 1.09, 1.14), 'macro_strength': 0.12,
        'macro_scale': 0.012, 'rough_min': 0.45, 'rough_max': 0.96,
        'ao_color_strength': 0.30, 'ao_strength': 0.90, 'specular': 0.34,
        'normal_scale': 1.00, 'target_repeat_m': 3.0, 'rotation_deg': 2.0,
        'detail_strength': 0.12, 'detail_normal_strength': 0.22, 'detail_uv_scale': 1.67,
        'wear_strength': 0.24, 'wear_scale': 0.016, 'wear_height': 42.0,
        'wet_roughness': 0.16, 'wear_tint': (0.68, 0.71, 0.67, 1.0),
    },
    'interior': {
        'desaturation': 0.40, 'tint': (1.08, 1.12, 1.20), 'macro_strength': 0.08,
        'macro_scale': 0.014, 'rough_min': 0.55, 'rough_max': 0.97,
        'ao_color_strength': 0.24, 'ao_strength': 0.90, 'specular': 0.34,
        'normal_scale': 1.00, 'target_repeat_m': 2.0, 'rotation_deg': 1.5,
        'detail_strength': 0.10, 'detail_normal_strength': 0.18, 'detail_uv_scale': 1.59,
        'wear_strength': 0.14, 'wear_scale': 0.016, 'wear_height': 38.0,
        'wet_roughness': 0.10, 'wear_tint': (0.70, 0.72, 0.70, 1.0),
    },
    'oak': {
        'desaturation': 0.00, 'tint': (1.00, 1.00, 1.00), 'macro_strength': 0.10,
        'macro_scale': 0.020, 'rough_min': 0.76, 'rough_max': 0.97,
        'ao_color_strength': 0.18, 'ao_strength': 0.80, 'specular': 0.22,
        'normal_scale': 1.13, 'target_repeat_m': 1.6, 'rotation_deg': 0.4,
        'detail_strength': 0.10, 'detail_normal_strength': 0.16, 'detail_uv_scale': 1.71,
        'wear_strength': 0.12, 'wear_scale': 0.022, 'wear_height': 65.0,
        'wet_roughness': 0.08, 'wear_tint': (0.66, 0.56, 0.43, 1.0),
    },
    'oak_alt': {
        'desaturation': 0.00, 'tint': (1.03, 1.00, 0.94), 'macro_strength': 0.12,
        'macro_scale': 0.018, 'rough_min': 0.78, 'rough_max': 0.97,
        'ao_color_strength': 0.18, 'ao_strength': 0.80, 'specular': 0.20,
        'normal_scale': 1.00, 'target_repeat_m': 1.5, 'rotation_deg': 0.6,
        'detail_strength': 0.12, 'detail_normal_strength': 0.18, 'detail_uv_scale': 1.77,
        'wear_strength': 0.14, 'wear_scale': 0.021, 'wear_height': 55.0,
        'wet_roughness': 0.08, 'wear_tint': (0.62, 0.51, 0.38, 1.0),
    },
    'oak_door': {
        'desaturation': 0.00, 'tint': (1.02, 1.00, 0.96), 'macro_strength': 0.08,
        'macro_scale': 0.022, 'rough_min': 0.76, 'rough_max': 0.96,
        'ao_color_strength': 0.16, 'ao_strength': 0.85, 'specular': 0.22,
        'normal_scale': 1.00, 'target_repeat_m': 1.6, 'rotation_deg': 0.5,
        'detail_strength': 0.09, 'detail_normal_strength': 0.15, 'detail_uv_scale': 1.63,
        'wear_strength': 0.12, 'wear_scale': 0.024, 'wear_height': 160.0,
        'wet_roughness': 0.06, 'wear_tint': (0.64, 0.53, 0.41, 1.0),
    },
    'slate': {
        'desaturation': 0.25, 'tint': (1.00, 1.00, 1.00), 'macro_strength': 0.12,
        'macro_scale': 0.015, 'rough_min': 0.60, 'rough_max': 0.95,
        'ao_color_strength': 0.25, 'ao_strength': 0.85, 'specular': 0.28,
        'normal_scale': 0.96, 'target_repeat_m': 1.6, 'rotation_deg': 0.0,
        'detail_strength': 0.10, 'detail_normal_strength': 0.16, 'detail_uv_scale': 1.73,
        'wear_strength': 0.0, 'wear_scale': 0.015, 'wear_height': 60.0,
        'wet_roughness': 0.0, 'wear_tint': (0.72, 0.74, 0.72, 1.0),
    },
}


def require(ok, message: str) -> None:
    if not ok:
        raise RuntimeError(message)


def package_path(asset) -> str:
    return str(asset.get_path_name()).split('.')[0]


def stable_bytes(text: str) -> bytes:
    return hashlib.sha256(text.encode('utf-8')).digest()


def stable_unit(text: str, index: int) -> float:
    return stable_bytes(text)[index % 32] / 255.0


def stable_signed(text: str, index: int) -> float:
    return stable_unit(text, index) * 2.0 - 1.0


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


def connect(source, output: str, target, input_name: str) -> None:
    source_candidates = [output]
    for candidate in ('', 'RGB', 'RGBA', 'XYZ', 'R', 'G', 'B', 'A', 'None'):
        if candidate not in source_candidates:
            source_candidates.append(candidate)
    source_candidates += [name for name in output_names(source) if name not in source_candidates]

    target_candidates = [input_name]
    for candidate in ('', 'None', 'Input', 'UVs', 'Coordinates', 'Position', 'InXY',
                      'A', 'B', 'X', 'Y', 'Value', 'Alpha'):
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
    raise RuntimeError(
        f'Cannot connect {source.get_class().get_name()}:{output_names(source)} -> '
        f'{target.get_class().get_name()}:{input_names(target)}'
    )


def connect_property(source, output: str, prop) -> None:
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


def enum_member(enum_name: str, candidates: tuple[str, ...], fallback=None):
    enum_type = getattr(ue, enum_name, None)
    if enum_type is not None:
        for name in candidates:
            value = getattr(enum_type, name, None)
            if value is not None:
                return value
    return fallback


def set_if_present(node, property_name: str, value) -> None:
    try:
        node.set_editor_property(property_name, value)
    except Exception:
        # Optional expression defaults are valid on engine-version drift.
        pass


def set_asset_property(asset, property_name: str, value) -> None:
    try:
        asset.set_editor_property(property_name, value)
    except Exception:
        pass


def scalar(material, name: str, value: float, x: int, y: int):
    return expression(
        material,
        ue.MaterialExpressionScalarParameter,
        x,
        y,
        parameter_name=name,
        default_value=float(value),
    )


def vector(material, name: str, value: tuple[float, float, float, float], x: int, y: int):
    return expression(
        material,
        ue.MaterialExpressionVectorParameter,
        x,
        y,
        parameter_name=name,
        default_value=ue.LinearColor(float(value[0]), float(value[1]), float(value[2]), float(value[3])),
    )


def constant(material, value: float, x: int, y: int):
    return expression(material, ue.MaterialExpressionConstant, x, y, r=float(value))


def mul(material, a, b, x: int, y: int):
    node = expression(material, ue.MaterialExpressionMultiply, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    return node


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


def div(material, a, b, x: int, y: int):
    node = expression(material, ue.MaterialExpressionDivide, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    return node


def lerp(material, a, b, alpha, x: int, y: int):
    node = expression(material, ue.MaterialExpressionLinearInterpolate, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    connect(alpha, '', node, 'Alpha')
    return node


def mask(material, source, components: str, x: int, y: int):
    node = expression(material, ue.MaterialExpressionComponentMask, x, y)
    for channel in 'rgba':
        node.set_editor_property(channel, channel in components.lower())
    connect(source, 'RGB', node, '')
    return node


def channel(material, source, component: str, x: int, y: int):
    return mask(material, source, component, x, y)


def append(material, a, b, x: int, y: int):
    node = expression(material, ue.MaterialExpressionAppendVector, x, y)
    connect(a, '', node, 'A')
    connect(b, '', node, 'B')
    return node


def cosine(material, value, x: int, y: int):
    node = expression(material, ue.MaterialExpressionCosine, x, y)
    # This node computes cos(2*pi*Input/Period). Our input is already radians,
    # so a 2*pi period makes the material rotation match the CPU-side angle.
    set_if_present(node, 'period', 6.283185307179586)
    connect(value, '', node, 'Value')
    return node


def sine(material, value, x: int, y: int):
    node = expression(material, ue.MaterialExpressionSine, x, y)
    set_if_present(node, 'period', 6.283185307179586)
    connect(value, '', node, 'Value')
    return node


def clamp01(material, value, x: int, y: int):
    node = expression(material, ue.MaterialExpressionClamp, x, y)
    connect(value, '', node, 'Input')
    set_if_present(node, 'min_default', 0.0)
    set_if_present(node, 'max_default', 1.0)
    return node


def texture_parameter(material, name: str, texture, sampler_type, uv, x: int, y: int):
    node = expression(
        material,
        ue.MaterialExpressionTextureSampleParameter2D,
        x,
        y,
        parameter_name=name,
        texture=texture,
        sampler_type=sampler_type,
    )
    connect(uv, '', node, 'UVs')
    return node


def is_overridden(instance, name: str) -> bool:
    try:
        return bool(MEL.is_material_instance_parameter_overridden(instance, name))
    except Exception:
        return True


def source_texture(instance, name: str, required: bool = True):
    try:
        texture = MEL.get_material_instance_texture_parameter_value(instance, name)
    except Exception:
        texture = None
    if required:
        require(texture is not None, f'{package_path(instance)} is missing texture parameter {name}')
    return texture


def layer_material(layer: str, index: int) -> str:
    return f'/Game/ThreeOriginal/{layer}/{layer}/Materials/{layer}_{index}'


def mapping(mesh: str, slot: int, source: str, mi: str, grade: str, glb: str,
            material_index: int, scan: str, use_ao: bool = True,
            target_repeat_m: float | None = None) -> dict[str, Any]:
    return {
        'mesh': mesh,
        'slot': slot,
        'source': source,
        'mi': mi,
        'grade': grade,
        'glb': glb,
        'material_index': material_index,
        'scan': scan,
        'use_ao': use_ao,
        'target_repeat_m': target_repeat_m,
    }


ARCH = '/Game/ThreeOriginal/architecture/architecture/StaticMeshes/architecture'
FLOOR = '/Game/ThreeOriginal/floors/floors/StaticMeshes/floors'
LANDMARK = '/Game/ThreeOriginal/landmarks/landmarks/StaticMeshes/landmarks'
WELL = '/Game/ThreeOriginal/well/well/StaticMeshes/well'

# Stable UStaticMesh package + slot mapping used by the runtime subsystem.
# The MI package names must not change: AshThreeSceneMaterials.cpp loads them
# by package path in PIE, packaged, and cooked builds.
MAPPINGS = [
    mapping(ARCH, 3, layer_material('architecture', 3), 'MI_AW_Scene_Arch03_Rubble', 'rubble', 'architecture', 3, 'castle_wall'),
    mapping(ARCH, 4, layer_material('architecture', 4), 'MI_AW_Scene_Arch04_RubbleAlt', 'rubble', 'architecture', 4, 'rustic_stone'),
    mapping(ARCH, 6, layer_material('architecture', 6), 'MI_AW_Scene_Arch06_Ashlar', 'ashlar', 'architecture', 6, 'medieval_blocks'),
    mapping(ARCH, 7, layer_material('architecture', 7), 'MI_AW_Scene_Arch07_RoughStone', 'rough', 'architecture', 7, 'rustic_stone'),
    mapping(ARCH, 8, layer_material('architecture', 8), 'MI_AW_Scene_Arch08_Trim', 'trim', 'architecture', 8, 'stone_pavers'),
    mapping(ARCH, 9, layer_material('architecture', 9), 'MI_AW_Scene_Arch09_Cobble', 'cobble', 'architecture', 9, 'cobblestone'),
    mapping(ARCH, 10, layer_material('architecture', 10), 'MI_AW_Scene_Arch10_Earth', 'earth', 'architecture', 10, 'mud_leaves'),
    mapping(ARCH, 11, layer_material('architecture', 11), 'MI_AW_Scene_Arch11_Flag', 'flag', 'architecture', 11, 'monastery_floor'),
    mapping(ARCH, 17, layer_material('architecture', 17), 'MI_AW_Scene_Arch17_Oak', 'oak', 'architecture', 17, 'dirty_planks'),
    mapping(ARCH, 18, layer_material('architecture', 18), 'MI_AW_Scene_Arch18_CobbleAlt', 'cobble', 'architecture', 18, 'stone_pavers'),
    mapping(ARCH, 22, layer_material('architecture', 22), 'MI_AW_Scene_Arch22_Slate', 'slate', 'architecture', 22, 'roof_slates'),

    mapping(FLOOR, 0, layer_material('floors', 0), 'MI_AW_Scene_Floor00_Rubble', 'rubble', 'floors', 0, 'castle_wall'),
    mapping(FLOOR, 2, layer_material('floors', 2), 'MI_AW_Scene_Floor02_Oak', 'oak', 'floors', 2, 'dirty_planks'),
    mapping(FLOOR, 3, layer_material('floors', 3), 'MI_AW_Scene_Floor03_RoughStone', 'rough', 'floors', 3, 'rustic_stone'),
    mapping(FLOOR, 4, layer_material('floors', 4), 'MI_AW_Scene_Floor04_Ashlar', 'ashlar', 'floors', 4, 'medieval_blocks'),
    mapping(FLOOR, 5, layer_material('floors', 5), 'MI_AW_Scene_Floor05_OakAlt', 'oak_alt', 'floors', 5, 'weathered_planks'),
    mapping(FLOOR, 6, layer_material('floors', 6), 'MI_AW_Scene_Floor06_InteriorStone', 'interior', 'floors', 6, 'worn_tile'),
    mapping(FLOOR, 7, layer_material('floors', 7), 'MI_AW_Scene_Floor07_RubbleAlt', 'rubble', 'floors', 7, 'rustic_stone'),
    mapping(FLOOR, 8, layer_material('floors', 8), 'MI_AW_Scene_Floor08_Trim', 'trim', 'floors', 8, 'stone_pavers'),
    mapping(FLOOR, 9, layer_material('floors', 9), 'MI_AW_Scene_Floor09_OakWorn', 'oak_alt', 'floors', 9, 'weathered_planks'),

    mapping(LANDMARK, 0, layer_material('landmarks', 0), 'MI_AW_Scene_Landmark00_Rubble', 'rubble', 'landmarks', 0, 'castle_wall'),
    mapping(LANDMARK, 4, layer_material('landmarks', 4), 'MI_AW_Scene_Landmark04_Ashlar', 'ashlar', 'landmarks', 4, 'medieval_blocks'),
    mapping(LANDMARK, 5, layer_material('landmarks', 5), 'MI_AW_Scene_Landmark05_RoughStone', 'rough', 'landmarks', 5, 'rustic_stone'),
    mapping(LANDMARK, 6, layer_material('landmarks', 6), 'MI_AW_Scene_Landmark06_Oak', 'oak', 'landmarks', 6, 'dirty_planks'),
    mapping(LANDMARK, 7, layer_material('landmarks', 7), 'MI_AW_Scene_Landmark07_Cobble', 'cobble', 'landmarks', 7, 'cobblestone'),
    mapping(LANDMARK, 8, layer_material('landmarks', 8), 'MI_AW_Scene_Landmark08_OakAlt', 'oak_alt', 'landmarks', 8, 'weathered_planks'),

    mapping(WELL, 0, layer_material('well', 0), 'MI_AW_Scene_Well00_Rubble', 'rubble', 'well', 0, 'castle_wall'),
    mapping(WELL, 1, layer_material('well', 1), 'MI_AW_Scene_Well01_RoughStone', 'rough', 'well', 1, 'rustic_stone', target_repeat_m=1.2),
    mapping(WELL, 3, layer_material('well', 3), 'MI_AW_Scene_Well03_Oak', 'oak', 'well', 3, 'dirty_planks'),
    mapping(WELL, 5, layer_material('well', 5), 'MI_AW_Scene_Well05_Roof', 'slate', 'well', 5, 'grey_roof'),

    mapping('/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_gatehouse', 0,
            '/Game/ThreePlayable/Doors/Materials/AW_Door_Gatehouse_Oak',
            'MI_AW_Scene_Door_GatehouseOak', 'oak_door', 'doors', 0, 'medieval_wood'),
    mapping('/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_chapelFrontL', 0,
            '/Game/ThreePlayable/Doors/Materials/AW_Door_Chapel_Oak',
            'MI_AW_Scene_Door_ChapelOak', 'oak_door', 'doors', 4, 'medieval_wood'),
    mapping('/Game/ThreePlayable/Doors/StaticMeshes/SM_AW_Door_chapelFrontR', 0,
            '/Game/ThreePlayable/Doors/Materials/AW_Door_Chapel_Oak',
            'MI_AW_Scene_Door_ChapelOak', 'oak_door', 'doors', 4, 'medieval_wood'),
]


_COMPONENTS = {
    5120: ('b', 1), 5121: ('B', 1), 5122: ('h', 2),
    5123: ('H', 2), 5125: ('I', 4), 5126: ('f', 4),
}
_DIMS = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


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
    require(gltf is not None, f'Missing GLB JSON chunk: {path}')
    require(binary or not gltf.get('buffers'), f'Missing GLB binary chunk: {path}')
    return gltf, binary


def accessor(gltf: dict[str, Any], binary: bytes, index: int) -> list[tuple[float, ...]]:
    desc = gltf['accessors'][index]
    require('bufferView' in desc, f'Sparse accessor {index} is unsupported')
    view = gltf['bufferViews'][desc['bufferView']]
    fmt, component_size = _COMPONENTS[int(desc['componentType'])]
    count = int(desc['count'])
    width = int(_DIMS[str(desc['type'])])
    stride = int(view.get('byteStride', width * component_size))
    start = int(view.get('byteOffset', 0)) + int(desc.get('byteOffset', 0))
    values = []
    for item in range(count):
        values.append(struct.unpack_from('<' + fmt * width, binary, start + item * stride))
    return values


def glb_uv_meters_per_unit(gltf: dict[str, Any], binary: bytes, material_index: int) -> float:
    # Area-weighted median prevents thousands of tiny trim/backing triangles from
    # overwhelming the large wall/floor faces that the playable camera sees.
    samples: list[tuple[float, float]] = []
    for mesh in gltf.get('meshes', []):
        for primitive in mesh.get('primitives', []):
            if int(primitive.get('material', -1)) != material_index:
                continue
            attributes = primitive['attributes']
            positions = accessor(gltf, binary, int(attributes['POSITION']))
            uvs = accessor(gltf, binary, int(attributes['TEXCOORD_0']))
            if 'indices' in primitive:
                indices = [int(value[0]) for value in accessor(gltf, binary, int(primitive['indices']))]
            else:
                indices = list(range(len(positions)))
            for triangle in range(0, len(indices) - 2, 3):
                corners = indices[triangle:triangle + 3]
                if max(corners) >= len(positions):
                    continue
                p = [positions[i] for i in corners]
                uv = [uvs[i] for i in corners]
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
    require(len(samples) >= 12, f'Material {material_index} has too few usable UV edges for scale measurement')
    ordered = sorted(samples, key=lambda sample: sample[0])
    total_area = sum(area for _, area in ordered)
    accumulator = 0.0
    for ratio, area in ordered:
        accumulator += area
        if accumulator >= total_area * 0.5:
            return float(ratio)
    return float(ordered[-1][0])


def validate_uv0_contract() -> None:
    glbs: dict[str, tuple[dict[str, Any], bytes]] = {}
    for info in MAPPINGS:
        glb_key = info['glb']
        if glb_key not in glbs:
            glb_path = SOURCE_ART / ('doors/Doors.glb' if glb_key == 'doors' else f'{glb_key}.glb')
            require(glb_path.is_file(), f'Missing source GLB: {glb_path}')
            glbs[glb_key] = read_glb(glb_path)

        data, binary = glbs[glb_key]
        material_index = int(info['material_index'])
        material = data['materials'][material_index]
        info['gltf_material'] = material
        texture_infos = [
            material.get('pbrMetallicRoughness', {}).get('baseColorTexture'),
            material.get('pbrMetallicRoughness', {}).get('metallicRoughnessTexture'),
            material.get('normalTexture'),
            material.get('occlusionTexture'),
        ]
        for texture_info in texture_infos:
            if not texture_info:
                continue
            require(int(texture_info.get('texCoord', 0)) == 0,
                    f"{glb_key} material {material_index} uses UV{texture_info.get('texCoord')}, expected UV0")
            require('KHR_texture_transform' not in texture_info.get('extensions', {}),
                    f'{glb_key} material {material_index} has KHR_texture_transform; '
                    'physical scale cannot be inferred safely')

        primitives = [
            primitive for mesh in data.get('meshes', []) for primitive in mesh.get('primitives', [])
            if int(primitive.get('material', -1)) == material_index
        ]
        require(primitives, f'{glb_key} material {material_index} has no primitive')
        require(all('TEXCOORD_0' in primitive.get('attributes', {}) for primitive in primitives),
                f'{glb_key} material {material_index} has no TEXCOORD_0')
        info['vertex_tint'] = all('COLOR_0' in primitive['attributes'] for primitive in primitives)

        authored_m = glb_uv_meters_per_unit(data, binary, material_index)
        grade = GRADES[info['grade']]
        target_m = float(info['target_repeat_m'] or grade['target_repeat_m'])
        uv_scale = authored_m / target_m
        require(0.04 <= uv_scale <= 8.0,
                f"{info['mi']}: implausible UV scale {uv_scale:.4f} ({authored_m:.3f} m -> {target_m:.3f} m)")
        info['authored_repeat_m'] = authored_m
        info['target_repeat_m'] = target_m
        info['uv_scale'] = uv_scale

    ue.log('ASH_SCENE_SURFACE_UV0_OK: all targeted GLB materials use UV0 with no texture transform')
    ue.log('ASH_SCENE_SURFACE_SCALE_OK: ' + ', '.join(
        f"{info['mi'].replace('MI_AW_Scene_', '')}={info['authored_repeat_m']:.2f}->{info['target_repeat_m']:.2f}m"
        for info in MAPPINGS
    ))


def verify_static_mesh_slots() -> None:
    meshes: dict[str, Any] = {}
    for info in MAPPINGS:
        mesh_path = info['mesh']
        if mesh_path not in meshes:
            mesh = ue.load_asset(mesh_path)
            require(isinstance(mesh, ue.StaticMesh), f'Missing StaticMesh {mesh_path}')
            meshes[mesh_path] = mesh

        mesh = meshes[mesh_path]
        slots = mesh.static_materials
        require(info['slot'] < len(slots),
                f"{mesh_path}: slot {info['slot']} out of range ({len(slots)})")
        current = slots[info['slot']].material_interface
        current_path = package_path(current) if current else ''
        if current_path != info['source']:
            matches = [
                index for index, slot in enumerate(slots)
                if slot.material_interface and package_path(slot.material_interface) == info['source']
            ]
            require(matches,
                    f"{mesh_path}: source material {info['source']} not present in slots")
            info['slot'] = matches[0]
            ue.log(f"ASH_SCENE_SURFACE_SLOT_MOVED: {mesh_path} {info['source']} -> {matches[0]}")

    ue.log(f'ASH_SCENE_SURFACE_SLOTS_OK: {len(meshes)} StaticMesh asset(s)')


def ensure_directory(path: str) -> None:
    if not ASSET.does_directory_exist(path):
        require(ASSET.make_directory(path), f'Cannot create {path}')


def delete_if_exists(path: str) -> None:
    if ASSET.does_asset_exist(path):
        require(ASSET.delete_asset(path), f'Cannot replace {path}')


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open('rb') as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def texture_size(texture) -> tuple[int, int]:
    for x_name, y_name in (
        ('blueprint_get_size_x', 'blueprint_get_size_y'),
        ('get_size_x', 'get_size_y'),
    ):
        try:
            return int(getattr(texture, x_name)()), int(getattr(texture, y_name)())
        except Exception:
            continue
    try:
        return int(texture.get_surface_width()), int(texture.get_surface_height())
    except Exception:
        return 0, 0


def configure_texture(texture, role: str) -> None:
    require(isinstance(texture, ue.Texture2D), f'{package_path(texture)} is not Texture2D')
    if role == 'base':
        set_asset_property(texture, 'srgb', True)
        set_asset_property(texture, 'compression_settings', ue.TextureCompressionSettings.TC_DEFAULT)
        set_asset_property(texture, 'lod_group', enum_member('TextureGroup', ('TEXTUREGROUP_WORLD',)))
    elif role == 'normal':
        set_asset_property(texture, 'srgb', False)
        set_asset_property(texture, 'compression_settings', ue.TextureCompressionSettings.TC_NORMALMAP)
        set_asset_property(texture, 'lod_group', enum_member(
            'TextureGroup', ('TEXTUREGROUP_WORLD_NORMAL_MAP', 'TEXTUREGROUP_WORLD')))
        # The staged images and the Web renderer both use the authored OpenGL
        # convention; no double green inversion is applied.
        set_asset_property(texture, 'flip_green_channel', False)
    elif role == 'arm':
        set_asset_property(texture, 'srgb', False)
        set_asset_property(texture, 'compression_settings', ue.TextureCompressionSettings.TC_MASKS)
        set_asset_property(texture, 'lod_group', enum_member('TextureGroup', ('TEXTUREGROUP_WORLD',)))
    else:
        raise RuntimeError(f'Unknown texture role {role}')

    set_asset_property(texture, 'compression_no_alpha', True)
    set_asset_property(texture, 'defer_compression', False)
    set_asset_property(texture, 'max_texture_size', 0)
    wrap = enum_member('TextureAddress', ('TA_WRAP',))
    set_asset_property(texture, 'address_x', wrap)
    set_asset_property(texture, 'address_y', wrap)
    set_asset_property(texture, 'mip_gen_settings', enum_member(
        'TextureMipGenSettings', ('TMGS_FROM_TEXTURE_GROUP', 'TMGS_NO_MIPMAPS', 'TMGS_NoMipmaps')))
    try:
        texture.update_resource()
    except Exception:
        pass
    require(ASSET.save_loaded_asset(texture, False), f'Cannot save {package_path(texture)}')

    expected_srgb = role == 'base'
    try:
        require(bool(texture.get_editor_property('srgb')) == expected_srgb,
                f'{package_path(texture)} sRGB={texture.get_editor_property("srgb")}')
    except RuntimeError:
        raise
    except Exception:
        pass
    try:
        expected_compression = (
            ue.TextureCompressionSettings.TC_NORMALMAP if role == 'normal'
            else ue.TextureCompressionSettings.TC_MASKS if role == 'arm'
            else ue.TextureCompressionSettings.TC_DEFAULT
        )
        require(texture.get_editor_property('compression_settings') == expected_compression,
                f'{package_path(texture)} compression={texture.get_editor_property("compression_settings")}')
    except RuntimeError:
        raise
    except Exception:
        pass


def import_source_texture(scan: dict[str, Any], role: str) -> Any:
    source_scan = str(scan['source_scan'])
    source_dir = STAGED_SCANS / source_scan
    file_name = {
        'base': f'{source_scan}_diff.jpg',
        'normal': f'{source_scan}_nor.jpg',
        'arm': f'{source_scan}_arm.png',
    }[role]
    source_file = source_dir / file_name
    require(source_file.is_file(), f'Missing staged scan texture: {source_file}')

    asset_scan = str(scan['asset_scan'])
    asset_dir = f'{TEXTURE_ROOT}/{asset_scan}'
    asset_name = {
        'base': f'T_{asset_scan}_diff',
        'normal': f'T_{asset_scan}_nor',
        'arm': f'T_{asset_scan}_arm',
    }[role]
    ensure_directory(TEXTURE_ROOT)
    ensure_directory(asset_dir)

    task = ue.AssetImportTask()
    task.filename = str(source_file)
    task.destination_path = asset_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    ASSET_TOOLS.import_asset_tasks([task])

    asset_path = f'{asset_dir}/{asset_name}'
    texture = ue.load_asset(asset_path)
    require(isinstance(texture, ue.Texture2D), f'Import failed: {asset_path}')
    configure_texture(texture, role)
    width, height = texture_size(texture)
    require(width >= 512 and height >= 512, f'{asset_path}: imported size {width}x{height}')
    ue.log(f'ASH_CINEMATIC_TEXTURE_IMPORT: {asset_path} {width}x{height} {role}')
    return texture


def prepare_scan_textures() -> dict[str, dict[str, Any]]:
    manifest = {}
    if STAGED_MANIFEST.is_file():
        manifest = json.loads(STAGED_MANIFEST.read_text())
    require(isinstance(manifest, dict), 'Invalid cinematic surface manifest')

    prepared: dict[str, dict[str, Any]] = {}
    for scan_name, scan in SCAN_SETS.items():
        textures: dict[str, Any] = {}
        if scan['mode'] == 'existing':
            for role, path in scan['textures'].items():
                texture = ue.load_asset(path)
                require(isinstance(texture, ue.Texture2D), f'Missing Texture2D {path}')
                textures[role] = texture
        elif scan['mode'] == 'source':
            source_scan = str(scan['source_scan'])
            entry = manifest.get('scans', {}).get(source_scan)
            require(isinstance(entry, dict), f'Manifest missing scan {source_scan}')
            expected = entry.get('files', {})
            for role in ('base', 'normal', 'arm'):
                file_name = {
                    'base': f'{source_scan}_diff.jpg',
                    'normal': f'{source_scan}_nor.jpg',
                    'arm': f'{source_scan}_arm.png',
                }[role]
                file_path = STAGED_SCANS / source_scan / file_name
                require(file_path.is_file(), f'Missing staged scan file {file_path}')
                manifest_role = {'base': 'diff', 'normal': 'nor', 'arm': 'arm'}[role]
                require(expected.get(manifest_role, {}).get('sha256') == sha256_file(file_path),
                        f'Staged scan hash mismatch for {file_path}')
                textures[role] = import_source_texture(scan, role)
        else:
            raise RuntimeError(f'Unknown scan mode {scan["mode"]}')
        prepared[scan_name] = textures

    for scan_name, textures in sorted(prepared.items()):
        sizes = []
        for role, texture in textures.items():
            width, height = texture_size(texture)
            if width and height:
                sizes.append(f'{role}={width}x{height}')
        ue.log(f'ASH_CINEMATIC_SCAN_READY: {scan_name} ' + ', '.join(sizes))
    return prepared


def parameter_names(material, kind: str) -> set[str]:
    getter = getattr(MEL, f'get_{kind}_parameter_names')
    try:
        return {str(name) for name in getter(material)}
    except Exception as error:
        raise RuntimeError(f'Cannot read {kind} parameter names from {package_path(material)}: {error}')


def require_parameters(material, kind: str, required: set[str]) -> set[str]:
    names = parameter_names(material, kind)
    missing = required - names
    require(not missing,
            f'{package_path(material)} missing {kind} parameters {sorted(missing)}; '
            f'available={sorted(names)}')
    return names


def create_material_asset(name: str):
    path = f'{ROOT}/{name}'
    delete_if_exists(path)
    material = ASSET_TOOLS.create_asset(name, ROOT, ue.Material, ue.MaterialFactoryNew())
    require(isinstance(material, ue.Material), f'Cannot create {path}')
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_OPAQUE)
    material.set_editor_property('two_sided', False)
    return material


def build_uv(material):
    uv = expression(material, ue.MaterialExpressionTextureCoordinate, -2850, 140, coordinate_index=0)
    set_if_present(uv, 'u_tiling', 1.0)
    set_if_present(uv, 'v_tiling', 1.0)
    set_if_present(uv, 'un_mirror_u', False)
    set_if_present(uv, 'un_mirror_v', False)

    uv_scale = scalar(material, 'UVScale', 1.0, -2850, 320)
    uv_rotation = scalar(material, 'UVRotationDegrees', 0.0, -2850, 440)
    uv_random_rotation = scalar(material, 'UVRandomRotationDegrees', 0.0, -2850, 560)
    uv_offset_u = scalar(material, 'UVOffsetU', 0.0, -2850, 680)
    uv_offset_v = scalar(material, 'UVOffsetV', 0.0, -2850, 800)
    detail_scale = scalar(material, 'DetailUVScale', 1.73, -2850, 920)
    detail_offset_u = scalar(material, 'DetailUVOffsetU', 0.0, -2850, 1040)
    detail_offset_v = scalar(material, 'DetailUVOffsetV', 0.0, -2850, 1160)

    half = constant(material, 0.5, -2600, 180)
    centered = sub(material, uv, half, -2450, 160)
    scaled = mul(material, centered, uv_scale, -2290, 160)

    per_instance = expression(material, ue.MaterialExpressionPerInstanceRandom, -2600, 540)
    random_degrees = mul(material, per_instance, uv_random_rotation, -2400, 520)
    angle_degrees = add(material, uv_rotation, random_degrees, -2210, 500)
    degree_to_radian = constant(material, 0.017453292519943295, -2400, 660)
    angle_radians = mul(material, angle_degrees, degree_to_radian, -2020, 500)
    cos_angle = cosine(material, angle_radians, -1840, 450)
    sin_angle = sine(material, angle_radians, -1840, 590)

    u = mask(material, scaled, 'r', -2120, 100)
    v = mask(material, scaled, 'g', -2120, 220)
    u_cos = mul(material, u, cos_angle, -1660, 80)
    v_sin = mul(material, v, sin_angle, -1660, 180)
    u_sin = mul(material, u, sin_angle, -1660, 280)
    v_cos = mul(material, v, cos_angle, -1660, 380)
    rotated_u = sub(material, u_cos, v_sin, -1480, 110)
    rotated_v = add(material, u_sin, v_cos, -1480, 300)
    rotated = append(material, rotated_u, rotated_v, -1300, 180)
    recentered = add(material, rotated, half, -1120, 180)
    base_offset = append(material, uv_offset_u, uv_offset_v, -1300, 680)
    base_uv = add(material, recentered, base_offset, -940, 200)

    detail_scaled = mul(material, base_uv, detail_scale, -1120, 850)
    detail_offset = append(material, detail_offset_u, detail_offset_v, -1300, 980)
    detail_uv = add(material, detail_scaled, detail_offset, -940, 880)
    return {
        'base': base_uv,
        'detail': detail_uv,
        'cos': cos_angle,
        'sin': sin_angle,
        'uv_scale': uv_scale,
        'uv_rotation': uv_rotation,
        'uv_random_rotation': uv_random_rotation,
        'uv_offset_u': uv_offset_u,
        'uv_offset_v': uv_offset_v,
        'detail_scale': detail_scale,
        'detail_offset_u': detail_offset_u,
        'detail_offset_v': detail_offset_v,
    }


def rotated_normal_xy(material, normal_sample, cos_angle, sin_angle, x: int, y: int):
    nx = mask(material, normal_sample, 'r', x, y)
    ny = mask(material, normal_sample, 'g', x, y + 80)
    nx_cos = mul(material, nx, cos_angle, x + 190, y)
    ny_sin = mul(material, ny, sin_angle, x + 190, y + 90)
    ny_cos = mul(material, ny, cos_angle, x + 190, y + 180)
    nx_sin = mul(material, nx, sin_angle, x + 190, y + 270)
    out_x = add(material, nx_cos, ny_sin, x + 390, y + 20)
    out_y = sub(material, ny_cos, nx_sin, x + 390, y + 210)
    return append(material, out_x, out_y, x + 570, y + 100)


def create_noise(material, position, scalar_name: str, value: float, x: int, y: int, levels: int):
    scale_parameter = scalar(material, scalar_name, value, x, y)
    scaled = mul(material, position, scale_parameter, x + 180, y)
    noise = expression(material, ue.MaterialExpressionNoise, x + 380, y)
    connect(scaled, '', noise, 'Position')
    set_if_present(noise, 'scale', 1.0)
    set_if_present(noise, 'quality', 2)
    set_if_present(noise, 'levels', levels)
    set_if_present(noise, 'output_min', 0.0)
    set_if_present(noise, 'output_max', 1.0)
    set_if_present(noise, 'level_scale', 2.0)
    set_if_present(noise, 'turbulence', False)
    noise_function = enum_member('NoiseFunction', (
        'NOISEFUNCTION_GradientALU', 'NOISEFUNCTION_GRADIENTALU',
        'GradientALU', 'GRADIENTALU',
    ))
    if noise_function is not None:
        set_if_present(noise, 'noise_function', noise_function)
    return noise


def create_master(name: str, use_ao: bool, default_source):
    material = create_material_asset(name)
    uv = build_uv(material)

    base_texture = source_texture(default_source, 'BaseColorTexture')
    normal_texture = source_texture(default_source, 'NormalTexture')
    mr_texture = source_texture(default_source, 'MetallicRoughnessTexture')
    ao_texture = source_texture(default_source, 'OcclusionTexture', required=use_ao)

    base = texture_parameter(material, 'BaseColorTexture', base_texture,
                             ue.MaterialSamplerType.SAMPLERTYPE_COLOR, uv['base'], -700, -720)
    normal = texture_parameter(material, 'NormalTexture', normal_texture,
                               ue.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv['base'], -700, -420)
    mr = texture_parameter(material, 'MetallicRoughnessTexture', mr_texture,
                           ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, uv['base'], -700, -120)
    ao = None
    if use_ao:
        ao = texture_parameter(material, 'OcclusionTexture', ao_texture,
                               ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, uv['base'], -700, 180)

    detail_base = texture_parameter(material, 'BaseColorTexture', base_texture,
                                    ue.MaterialSamplerType.SAMPLERTYPE_COLOR, uv['detail'], -700, 520)
    detail_normal = texture_parameter(material, 'NormalTexture', normal_texture,
                                      ue.MaterialSamplerType.SAMPLERTYPE_NORMAL, uv['detail'], -700, 820)

    tint = vector(material, 'Tint', (1.0, 1.0, 1.0, 1.0), -2850, 1380)
    wear_tint = vector(material, 'WearTint', (0.68, 0.70, 0.64, 1.0), -2850, 1500)
    desaturation = scalar(material, 'Desaturation', 0.60, -2850, 1620)
    normal_strength = scalar(material, 'NormalStrength', 1.0, -2850, 1740)
    detail_normal_strength = scalar(material, 'DetailNormalStrength', 0.2, -2850, 1860)
    roughness_scale = scalar(material, 'RoughnessScale', 1.0, -2850, 1980)
    roughness_min = scalar(material, 'RoughnessMin', 0.55, -2850, 2100)
    roughness_max = scalar(material, 'RoughnessMax', 0.97, -2850, 2220)
    metallic_scale = scalar(material, 'MetallicScale', 1.0, -2850, 2340)
    specular = scalar(material, 'Specular', 0.34, -2850, 2460)
    macro_strength = scalar(material, 'MacroStrength', 0.10, -2850, 2580)
    detail_strength = scalar(material, 'DetailStrength', 0.12, -2850, 2700)
    wear_strength = scalar(material, 'WearStrength', 0.15, -2850, 2820)
    wet_roughness = scalar(material, 'WetRoughness', 0.12, -2850, 2940)
    wear_height = scalar(material, 'WearHeight', 70.0, -2850, 3060)
    ao_strength = scalar(material, 'AOStrength', 0.90, -2850, 3180)
    ao_color_strength = scalar(material, 'AOColorStrength', 0.30, -2850, 3300)

    desat = expression(material, ue.MaterialExpressionDesaturation, -450, -700)
    connect(base, 'RGB', desat, 'Input')
    connect(desaturation, '', desat, 'Fraction')
    tinted = mul(material, desat, tint, -230, -620)

    vertex = expression(material, ue.MaterialExpressionVertexColor, -430, -360)
    vertex_amount = scalar(material, 'UseVertexTint', 1.0, -620, -300)
    white = constant(material, 1.0, -620, -390)
    vertex_tint = lerp(material, white, vertex, vertex_amount, -250, -360)
    base_with_vertex = mul(material, tinted, vertex_tint, 20, -580)

    base_for_cavity = base_with_vertex
    if use_ao:
        ao_r = channel(material, ao, 'r', -430, -100)
        cavity = sub(material, constant(material, 1.0, -430, 10), ao_r, -230, -90)
        cavity_amount = mul(material, cavity, ao_color_strength, -50, -80)
        cavity_factor = sub(material, constant(material, 1.0, -50, 40), cavity_amount, 140, -70)
        base_for_cavity = mul(material, base_with_vertex, cavity_factor, 330, -540)

    detail_desat = expression(material, ue.MaterialExpressionDesaturation, -450, 520)
    connect(detail_base, 'RGB', detail_desat, 'Input')
    connect(desaturation, '', detail_desat, 'Fraction')
    detail_centered = add(material, detail_desat, constant(material, 0.5, -430, 650), -230, 560)
    detail_factor = lerp(material, constant(material, 1.0, -230, 720), detail_centered,
                         detail_strength, 20, 610)
    base_with_detail = mul(material, base_for_cavity, detail_factor, 520, -500)

    world = expression(material, ue.MaterialExpressionWorldPosition, -430, 1120)
    macro_noise = create_noise(material, world, 'MacroScale', 0.012, -230, 1050, 3)
    macro_delta = sub(material, macro_noise, constant(material, 0.5, 120, 1080), 320, 1080)
    macro_double = mul(material, macro_delta, constant(material, 2.0, 320, 1180), 500, 1100)
    macro_amount = mul(material, macro_double, macro_strength, 680, 1120)
    macro_factor = add(material, macro_amount, constant(material, 1.0, 680, 1250), 850, 1140)
    base_with_macro = mul(material, base_with_detail, macro_factor, 1030, -430)

    world_z = channel(material, world, 'b', 320, 1450)
    height_ratio = div(material, world_z, wear_height, 500, 1450)
    height_clamped = clamp01(material, height_ratio, 680, 1450)
    height_mask = sub(material, constant(material, 1.0, 850, 1450), height_clamped, 1030, 1460)
    wear_noise = create_noise(material, world, 'WearScale', 0.018, 500, 1690, 1)
    wear_low = sub(material, wear_noise, constant(material, 0.55, 850, 1700), 1040, 1700)
    wear_span = div(material, wear_low, constant(material, 0.35, 1040, 1800), 1210, 1710)
    wear_ramp = clamp01(material, wear_span, 1380, 1710)
    wear_local = mul(material, height_mask, wear_ramp, 1550, 1530)
    wear_amount = mul(material, wear_local, wear_strength, 1720, 1560)
    wear_factor = lerp(material, constant(material, 1.0, 1720, 1700), wear_tint,
                       wear_amount, 1890, 1580)
    final_base = mul(material, base_with_macro, wear_factor, 2060, -320)
    connect_property(final_base, 'RGB', ue.MaterialProperty.MP_BASE_COLOR)

    rotated_base_normal = rotated_normal_xy(material, normal, uv['cos'], uv['sin'], -430, -1250)
    rotated_detail_normal = rotated_normal_xy(material, detail_normal, uv['cos'], uv['sin'], -430, -880)
    base_normal_scaled = mul(material, rotated_base_normal, normal_strength, 150, -1130)
    detail_normal_scaled_amount = mul(material, normal_strength, detail_normal_strength, 150, -930)
    detail_normal_scaled = mul(material, rotated_detail_normal, detail_normal_scaled_amount, 330, -900)
    combined_normal = add(material, base_normal_scaled, detail_normal_scaled, 520, -1060)
    derived_normal = expression(material, ue.MaterialExpressionDeriveNormalZ, 720, -1060)
    connect(combined_normal, '', derived_normal, 'InXY')
    connect_property(derived_normal, '', ue.MaterialProperty.MP_NORMAL)

    rough_g = channel(material, mr, 'g', -430, 350)
    rough_scaled = mul(material, rough_g, roughness_scale, -230, 350)
    rough_clamped = clamp01(material, rough_scaled, -50, 350)
    rough = lerp(material, roughness_min, roughness_max, rough_clamped, 140, 380)
    wet_amount = mul(material, wear_amount, wet_roughness, 320, 520)
    wet_factor = sub(material, constant(material, 1.0, 320, 620), wet_amount, 500, 530)
    rough_wet = mul(material, rough, wet_factor, 680, 430)
    rough_final = clamp01(material, rough_wet, 850, 450)
    connect_property(rough_final, '', ue.MaterialProperty.MP_ROUGHNESS)

    metal_b = channel(material, mr, 'b', -430, 760)
    metallic = mul(material, metal_b, metallic_scale, -230, 760)
    connect_property(metallic, '', ue.MaterialProperty.MP_METALLIC)
    specular_property = getattr(ue.MaterialProperty, 'MP_SPECULAR', None)
    if specular_property is not None:
        connect_property(specular, '', specular_property)

    if use_ao:
        ao_r = channel(material, ao, 'r', -430, 1000)
        ao_mix = lerp(material, constant(material, 1.0, -230, 1120), ao_r,
                      ao_strength, 20, 1020)
        connect_property(ao_mix, 'R', ue.MaterialProperty.MP_AMBIENT_OCCLUSION)

    errors = MEL.recompile_material(material)
    require(not errors, f'{name}: material compile errors: ' + '; '.join(str(e) for e in errors))

    texture_parameters = {'BaseColorTexture', 'NormalTexture', 'MetallicRoughnessTexture'}
    if use_ao:
        texture_parameters.add('OcclusionTexture')
    require_parameters(material, 'texture', texture_parameters)
    require_parameters(material, 'vector', {'Tint', 'WearTint'})
    scalar_parameters = {
        'UseVertexTint', 'Desaturation', 'NormalStrength', 'DetailNormalStrength',
        'RoughnessScale', 'RoughnessMin', 'RoughnessMax', 'MetallicScale', 'Specular',
        'MacroStrength', 'MacroScale', 'DetailStrength', 'UVScale',
        'UVOffsetU', 'UVOffsetV', 'UVRotationDegrees', 'UVRandomRotationDegrees',
        'DetailUVScale', 'DetailUVOffsetU', 'DetailUVOffsetV', 'WearStrength',
        'WearScale', 'WearHeight', 'WetRoughness',
    }
    if use_ao:
        scalar_parameters.update({'AOStrength', 'AOColorStrength'})
    require_parameters(material, 'scalar', scalar_parameters)
    require(ASSET.save_loaded_asset(material, False), f'Cannot save {name}')
    ue.log(f'ASH_SCENE_SURFACE_MASTER: {name} {package_path(material)}')
    return material


def preflight_source_materials() -> None:
    sources: dict[str, Any] = {}
    for info in MAPPINGS:
        path = info['source']
        if path not in sources:
            source = ue.load_asset(path)
            require(isinstance(source, ue.MaterialInstanceConstant),
                    f'Source is not MaterialInstanceConstant: {path}')
            source_texture(source, 'BaseColorTexture')
            source_texture(source, 'NormalTexture')
            source_texture(source, 'MetallicRoughnessTexture')
            sources[path] = source
    ue.log(f'ASH_SCENE_SURFACE_SOURCE_BINDINGS_OK: {len(sources)} authored source MIC(s)')


def create_instance(name: str, parent):
    path = f'{ROOT}/{name}'
    delete_if_exists(path)
    factory = ue.MaterialInstanceConstantFactoryNew()
    try:
        factory.set_editor_property('initial_parent', parent)
    except Exception:
        pass
    instance = ASSET_TOOLS.create_asset(name, ROOT, ue.MaterialInstanceConstant, factory)
    require(isinstance(instance, ue.MaterialInstanceConstant), f'Cannot create {path}')
    MEL.set_material_instance_parent(instance, parent)
    MEL.update_material_instance(instance)
    return instance


def apply_mapping(info: dict[str, Any], parent, scan_textures: dict[str, Any]):
    source = ue.load_asset(info['source'])
    require(isinstance(source, ue.MaterialInstanceConstant),
            f"Source is not MaterialInstanceConstant: {info['source']}")
    # Verify the source still exposes the authored texture bindings before the
    # generated MIC takes over. This makes a reordered reimport fail loudly.
    source_texture(source, 'BaseColorTexture')
    source_texture(source, 'NormalTexture')
    source_texture(source, 'MetallicRoughnessTexture')
    # AO comes from the real ARM scan now. The original GLB may have no
    # occlusion image at all (for example architecture_22), so only the three
    # authored PBR bindings are required to be intact on the old MIC.

    instance = create_instance(info['mi'], parent)
    base = scan_textures['base']
    normal = scan_textures['normal']
    arm = scan_textures['arm']
    expected_textures = {
        'BaseColorTexture': base,
        'NormalTexture': normal,
        'MetallicRoughnessTexture': arm,
    }
    if info['use_ao']:
        expected_textures['OcclusionTexture'] = arm

    master_texture_names = require_parameters(parent, 'texture', set(expected_textures))
    master_vector_names = require_parameters(parent, 'vector', {'Tint', 'WearTint'})
    master_scalar_names = require_parameters(
        parent, 'scalar',
        {'UseVertexTint', 'Desaturation', 'NormalStrength', 'DetailNormalStrength',
         'RoughnessScale', 'RoughnessMin', 'RoughnessMax', 'MetallicScale', 'Specular',
         'MacroStrength', 'MacroScale', 'DetailStrength', 'UVScale', 'UVOffsetU',
         'UVOffsetV', 'UVRotationDegrees', 'UVRandomRotationDegrees', 'DetailUVScale',
         'DetailUVOffsetU', 'DetailUVOffsetV', 'WearStrength', 'WearScale', 'WearHeight',
         'WetRoughness'} |
        ({'AOStrength', 'AOColorStrength'} if info['use_ao'] else set()))

    texture_setter_results: dict[str, bool] = {}

    def set_texture(parameter_name: str, texture) -> None:
        require(parameter_name in master_texture_names,
                f"{info['mi']}: master has no texture parameter {parameter_name}")
        require(MEL.set_material_instance_parameter_override(instance, parameter_name, True),
                f"{info['mi']}: cannot override {parameter_name}")
        # UE 5.8 can return False on a freshly created MIC even though the
        # texture override metadata and value are applied. The authoritative
        # acceptance test is the post-update override flag + readback below.
        texture_setter_results[parameter_name] = bool(
            MEL.set_material_instance_texture_parameter_value(instance, parameter_name, texture)
        )

    for parameter_name, texture in expected_textures.items():
        set_texture(parameter_name, texture)

    grade = GRADES[info['grade']]
    material_spec = info['gltf_material']
    pbr = material_spec.get('pbrMetallicRoughness', {})
    factor = pbr.get('baseColorFactor', (1.0, 1.0, 1.0, 1.0))
    tint_value = grade['tint']
    final_tint = (
        float(factor[0]) * float(tint_value[0]),
        float(factor[1]) * float(tint_value[1]),
        float(factor[2]) * float(tint_value[2]),
        1.0,
    )
    source_normal_scale = material_spec.get('normalTexture', {}).get('scale', 1.0)
    source_roughness_factor = pbr.get('roughnessFactor', 1.0)
    source_metallic_factor = pbr.get('metallicFactor', 1.0)

    require(MEL.set_material_instance_parameter_override(instance, 'Tint', True),
            f"{info['mi']}: cannot override Tint")
    MEL.set_material_instance_vector_parameter_value(instance, 'Tint', ue.LinearColor(*final_tint))
    require(MEL.set_material_instance_parameter_override(instance, 'WearTint', True),
            f"{info['mi']}: cannot override WearTint")
    wear_tint = grade['wear_tint']
    MEL.set_material_instance_vector_parameter_value(
        instance, 'WearTint', ue.LinearColor(*wear_tint))

    rotation_span = float(grade['rotation_deg'])
    uv_rotation = stable_signed(info['mi'], 0) * rotation_span * 0.35
    uv_random_rotation = rotation_span * 0.65
    uv_offset_u = stable_unit(info['mi'], 7)
    uv_offset_v = stable_unit(info['mi'], 11)
    detail_offset_u = stable_unit(info['mi'], 17)
    detail_offset_v = stable_unit(info['mi'], 23)

    scalars = {
        'UseVertexTint': float(info['vertex_tint']),
        'Desaturation': float(grade['desaturation']),
        'MacroStrength': float(grade['macro_strength']),
        'MacroScale': float(grade['macro_scale']),
        'NormalStrength': float(source_normal_scale) * float(grade['normal_scale']),
        'DetailNormalStrength': float(grade['detail_normal_strength']),
        'RoughnessScale': float(source_roughness_factor),
        'RoughnessMin': float(grade['rough_min']),
        'RoughnessMax': float(grade['rough_max']),
        'MetallicScale': float(source_metallic_factor),
        'Specular': float(grade['specular']),
        'UVScale': float(info['uv_scale']),
        'UVOffsetU': float(uv_offset_u),
        'UVOffsetV': float(uv_offset_v),
        'UVRotationDegrees': float(uv_rotation),
        'UVRandomRotationDegrees': float(uv_random_rotation),
        'DetailStrength': float(grade['detail_strength']),
        'DetailUVScale': float(grade['detail_uv_scale']),
        'DetailUVOffsetU': float(detail_offset_u),
        'DetailUVOffsetV': float(detail_offset_v),
        'WearStrength': float(grade['wear_strength']),
        'WearScale': float(grade['wear_scale']),
        'WearHeight': float(grade['wear_height']),
        'WetRoughness': float(grade['wet_roughness']),
    }
    if info['use_ao']:
        scalars['AOStrength'] = float(grade['ao_strength'])
        scalars['AOColorStrength'] = float(grade['ao_color_strength'])

    for parameter_name, value in scalars.items():
        require(parameter_name in master_scalar_names,
                f"{info['mi']}: master has no scalar parameter {parameter_name}")
        require(MEL.set_material_instance_parameter_override(instance, parameter_name, True),
                f"{info['mi']}: cannot override {parameter_name}")
        MEL.set_material_instance_scalar_parameter_value(instance, parameter_name, float(value))

    MEL.update_material_instance(instance)

    lazy_texture_setters: list[str] = []
    for parameter_name, expected in expected_textures.items():
        readback = MEL.get_material_instance_texture_parameter_value(instance, parameter_name)
        overridden = MEL.is_material_instance_parameter_overridden(instance, parameter_name)
        setter_result = texture_setter_results.get(parameter_name, False)
        if not setter_result:
            lazy_texture_setters.append(parameter_name)
        require(overridden,
                f"{info['mi']}: {parameter_name} override flag missing "
                f"(setter={setter_result})")
        require(readback is not None and package_path(readback) == package_path(expected),
                f"{info['mi']}: {parameter_name} setter={setter_result} "
                f"readback={package_path(readback) if readback else 'None'} "
                f"expected={package_path(expected)}")

    tint_readback = MEL.get_material_instance_vector_parameter_value(instance, 'Tint')
    require(MEL.is_material_instance_parameter_overridden(instance, 'Tint'),
            f"{info['mi']}: Tint override flag missing")
    require(max(abs(tint_readback.r - final_tint[0]),
                abs(tint_readback.g - final_tint[1]),
                abs(tint_readback.b - final_tint[2])) < 0.002,
            f"{info['mi']}: Tint readback mismatch {tint_readback}")

    wear_readback = MEL.get_material_instance_vector_parameter_value(instance, 'WearTint')
    require(MEL.is_material_instance_parameter_overridden(instance, 'WearTint'),
            f"{info['mi']}: WearTint override flag missing")
    require(max(abs(wear_readback.r - wear_tint[0]),
                abs(wear_readback.g - wear_tint[1]),
                abs(wear_readback.b - wear_tint[2])) < 0.002,
            f"{info['mi']}: WearTint readback mismatch {wear_readback}")

    for parameter_name, expected in scalars.items():
        readback = MEL.get_material_instance_scalar_parameter_value(instance, parameter_name)
        require(MEL.is_material_instance_parameter_overridden(instance, parameter_name),
                f"{info['mi']}: {parameter_name} override flag missing")
        require(abs(float(readback) - float(expected)) < 0.002,
                f"{info['mi']}: {parameter_name} readback={readback} expected={expected}")

    if lazy_texture_setters:
        ue.log(
            f"ASH_SCENE_SURFACE_LAZY_SETTER_OK: {info['mi']} rejected-but-readback-valid="
            + ','.join(lazy_texture_setters)
        )

    require(ASSET.save_loaded_asset(instance, False), f"Cannot save {info['mi']}")
    lazy_suffix = f" lazy_setters={','.join(lazy_texture_setters)}" if lazy_texture_setters else ""
    ue.log(
        f"ASH_SCENE_SURFACE_INSTANCE: {info['mi']} scan={info['scan']} "
        f"repeat={info['target_repeat_m']:.2f}m authored={info['authored_repeat_m']:.2f}m "
        f"uv_scale={info['uv_scale']:.3f} rotation={uv_rotation:.2f}+/-{uv_random_rotation:.2f}deg"
        + lazy_suffix
    )


def main() -> None:
    ensure_directory(ROOT)
    ensure_directory(TEXTURE_ROOT)

    validate_uv0_contract()
    verify_static_mesh_slots()

    # Preflight/import all scans and all authored source Material Instances
    # before deleting any generated material. A bad source cannot leave the
    # runtime material package set half-replaced.
    scan_textures = prepare_scan_textures()
    preflight_source_materials()

    default_source_path = layer_material('architecture', 3)
    default_source = ue.load_asset(default_source_path)
    require(isinstance(default_source, ue.MaterialInstanceConstant),
            f'Missing default source {default_source_path}')

    for info in MAPPINGS:
        delete_if_exists(f"{ROOT}/{info['mi']}")
    delete_if_exists(f'{ROOT}/{AO_MASTER_NAME}')
    delete_if_exists(f'{ROOT}/{NO_AO_MASTER_NAME}')

    ao_master = create_master(AO_MASTER_NAME, True, default_source)
    create_master(NO_AO_MASTER_NAME, False, default_source)

    for info in MAPPINGS:
        apply_mapping(info, ao_master, scan_textures[info['scan']])

    ue.log(
        f"ASH_SCENE_SURFACE_OK: {len({m['mi'] for m in MAPPINGS})} distinct instances, "
        f"{len(MAPPINGS)} mapped slots under {ROOT}"
    )


if __name__ == '__main__':
    main()
