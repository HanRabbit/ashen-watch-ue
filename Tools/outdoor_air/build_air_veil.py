"""Author M_AW_AirVeil, a soft non-particle walkway-dust fallback.

Run this asset commandlet (not a build or cook):
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript \
    -script=Tools/outdoor_air/build_air_veil.py -unattended -NullRHI

The script is project-independent: it can also be run against a temporary
project when the game module has not yet been linked by the integrator.
"""
from pathlib import Path
import unreal as u

assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
folder = '/Game/ThreePlayable/Atmosphere/Materials'
name = 'M_AW_AirVeil'
path = f'{folder}/{name}'
# Preserve references and replace just the material graph on re-authoring.
material = (assets.load_asset(path) if assets.does_asset_exist(path) else
            u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew()))
assert material, path
material.modify()
material.set_editor_property('material_domain', u.MaterialDomain.MD_SURFACE)
material.set_editor_property('blend_mode', u.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property('two_sided', True)
for key, value in (
    ('used_with_instanced_static_meshes', True),
    ('used_with_nanite', False),
):
    try:
        material.set_editor_property(key, value)
    except Exception as exc:
        u.log_warning(f'ASH_AIR_VEIL skip {key}: {exc}')
# The material is a CDO dependency; do not delete rooted expressions. Update nodes in place.
existing = list(edit.get_material_expressions(material))

def node(cls, x, y):
    for e in existing:
        if isinstance(e, cls) and edit.get_material_expression_node_position(e) == (x, y):
            return e
    return edit.create_material_expression(material, cls, x, y)

world = node(u.MaterialExpressionWorldPosition, -900, 0)
local = node(u.MaterialExpressionTransformPosition, -660, 0)
local.set_editor_property('transform_source_type', u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
local.set_editor_property('transform_type', u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
assert edit.connect_material_expressions(world, '', local, '')

camera = node(u.MaterialExpressionCameraPositionWS, -900, -170)
eye = node(u.MaterialExpressionTransformPosition, -660, -170)
eye.set_editor_property('transform_source_type', u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
eye.set_editor_property('transform_type', u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
assert edit.connect_material_expressions(camera, '', eye, '')

time = node(u.MaterialExpressionTime, -660, 150)
density = node(u.MaterialExpressionScalarParameter, -660, 240)
density.set_editor_property('parameter_name', 'AirDensity')
density.set_editor_property('default_value', 0.0)
tint = node(u.MaterialExpressionVectorParameter, -660, 360)
tint.set_editor_property('parameter_name', 'Tint')
tint.set_editor_property('default_value', u.LinearColor(.30, .31, .33, 1.0))

custom = node(u.MaterialExpressionCustom, -300, 50)
custom.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1)
custom.set_editor_property('code', Path(__file__).with_name('air_veil.hlsl').read_text())
pins = []
for pin_name in ('Pos', 'Eye', 'Seconds', 'Density'):
    pin = u.CustomInput()
    pin.set_editor_property('input_name', pin_name)
    pins.append(pin)
custom.set_editor_property('inputs', pins)
assert edit.connect_material_expressions(local, '', custom, 'Pos')
assert edit.connect_material_expressions(eye, '', custom, 'Eye')
assert edit.connect_material_expressions(time, '', custom, 'Seconds')
assert edit.connect_material_expressions(density, '', custom, 'Density')

fade = node(u.MaterialExpressionDepthFade, -300, 260)
fade.set_editor_property('fade_distance_default', 35.0)
opacity = node(u.MaterialExpressionMultiply, -40, 130)
assert edit.connect_material_expressions(custom, '', opacity, 'A')
assert edit.connect_material_expressions(fade, '', opacity, 'B')
assert edit.connect_material_property(tint, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
assert edit.connect_material_property(opacity, '', u.MaterialProperty.MP_OPACITY)

errors = edit.recompile_material(material)
assert not errors, errors
assert assets.save_loaded_asset(material, False), path
u.log('ASH_AIR_VEIL_MATERIAL_OK')
