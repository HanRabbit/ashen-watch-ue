"""Create/update M_AW_QuarryCames in Unreal Editor Python.

This is intentionally not run by the offline mask builder. Import
generated/T_AW_QuarryCames_Mask.png as
/Game/ThreePlayable/CinematicChapel/Textures/T_AW_QuarryCames_Mask first, then
run this script from an existing UE Python/editor session. It only creates a
material asset; it does not bind it to a mesh or touch a map.
"""
import json
from pathlib import Path

import unreal as ue

ROOT = Path(__file__).resolve().parent
SPEC = json.loads((ROOT / "generated/M_AW_QuarryCames.material.json").read_text())
MASK_PATH = SPEC["mask_texture"]
NORMAL_PATH = SPEC["normal_texture"]
MATERIAL_ROOT = "/Game/ThreePlayable/CinematicChapel"
MATERIAL_NAME = "M_AW_QuarryCames"
MATERIAL_PATH = MATERIAL_ROOT + "/" + MATERIAL_NAME

asset = ue.EditorAssetLibrary
ml = ue.MaterialEditingLibrary


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


if not asset.does_asset_exist(MASK_PATH):
    src = ROOT / 'generated/T_AW_QuarryCames_Mask.png'
    require(src.is_file(), 'Run build_cames.py first')
    task = ue.AssetImportTask()
    task.filename = str(src)
    task.destination_path, task.destination_name = MASK_PATH.rsplit('/', 1)
    task.automated = True
    task.replace_existing = False
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
mask = ue.load_asset(MASK_PATH)
require(isinstance(mask, ue.Texture2D), "Import the generated cames mask first: " + MASK_PATH)
mask.set_editor_property("srgb", False)
mask.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
mask.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
mask.set_editor_property("filter", ue.TextureFilter.TF_TRILINEAR)
# Preserve coverage in the actual channel the graph clips, not alpha (uniform 255).
mask.set_editor_property("do_scale_mips_for_alpha_coverage", True)
mask.set_editor_property("alpha_coverage_thresholds", ue.Vector4(0., .42, 0., 0.))
mask.set_editor_property("address_x", ue.TextureAddress.TA_WRAP)
mask.set_editor_property("address_y", ue.TextureAddress.TA_WRAP)
require(asset.save_loaded_asset(mask, False), "Cannot save cames mask settings")

normal = ue.load_asset(NORMAL_PATH)
require(isinstance(normal, ue.Texture2D), "Missing source chapel normal texture")

if not asset.does_directory_exist(MATERIAL_ROOT):
    asset.make_directory(MATERIAL_ROOT)
if asset.does_asset_exist(MATERIAL_PATH):
    material = ue.load_asset(MATERIAL_PATH)
else:
    material = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        MATERIAL_NAME, MATERIAL_ROOT, ue.Material, ue.MaterialFactoryNew()
    )
require(isinstance(material, ue.Material), "Could not create " + MATERIAL_PATH)

ml.delete_all_material_expressions(material)
material.set_editor_property("two_sided", True)
material.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
material.set_editor_property("opacity_mask_clip_value", float(SPEC["opacity_mask_clip"]))


def node(cls, x, y, **props):
    expression = ml.create_material_expression(material, cls, x, y)
    require(expression is not None, "Could not create " + cls.__name__)
    for key, value in props.items():
        expression.set_editor_property(key, value)
    return expression


def wire(source_expression, output, target_expression, pin):
    require(
        ml.connect_material_expressions(source_expression, output, target_expression, pin),
        "Cannot connect " + pin,
    )


def output(expression, channel, prop):
    require(ml.connect_material_property(expression, channel, prop), "Cannot output " + str(prop))


def constant(value, x, y):
    return node(ue.MaterialExpressionConstant, x, y, r=float(value))


uv = node(ue.MaterialExpressionTextureCoordinate, -1000, -500)
mask_sample = node(
    ue.MaterialExpressionTextureSample,
    -760,
    -260,
    texture=mask,
    sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS,
)
normal_sample = node(
    ue.MaterialExpressionTextureSample,
    -760,
    120,
    texture=normal,
    sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,
)
wire(uv, "", mask_sample, "UVs")
wire(uv, "", normal_sample, "UVs")

# The green channel is the exact Web alphaMap channel. Do not use R: it is
# intentionally zero in the generated PNG.
output(mask_sample, "G", ue.MaterialProperty.MP_OPACITY_MASK)
output(normal_sample, "RGB", ue.MaterialProperty.MP_NORMAL)

base = node(
    ue.MaterialExpressionConstant3Vector,
    -520,
    -650,
    constant=ue.LinearColor(*SPEC["base_color_factor"]),
)
output(base, "", ue.MaterialProperty.MP_BASE_COLOR)
output(constant(SPEC["metallic"], -420, 420), "", ue.MaterialProperty.MP_METALLIC)
output(constant(SPEC["roughness"], -420, 560), "", ue.MaterialProperty.MP_ROUGHNESS)

require(not ml.recompile_material(material), "Material graph failed to compile")
require(asset.save_loaded_asset(material, False), "Cannot save " + MATERIAL_PATH)
ue.log("ASH_QUARRY_CAMES_READY " + material.get_path_name())
