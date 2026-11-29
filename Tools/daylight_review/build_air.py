"""Editor commandlet: rebuild only M_AW_ApertureAir from window_air.hlsl."""
from pathlib import Path

import unreal as u

assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
folder = '/Game/ThreePlayable/Atmosphere/Materials'
name = 'M_AW_ApertureAir'
path = f'{folder}/{name}'
material = (
    assets.load_asset(path) if assets.does_asset_exist(path)
    else u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
)
assert material, path
material.modify()
material.set_editor_property('material_domain', u.MaterialDomain.MD_VOLUME)
material.set_editor_property('blend_mode', u.BlendMode.BLEND_ADDITIVE)
edit.delete_all_material_expressions(material)


def node(cls, x, y):
    return edit.create_material_expression(material, cls, x, y)


world = node(u.MaterialExpressionWorldPosition, -880, 0)
local = node(u.MaterialExpressionTransformPosition, -640, 0)
local.set_editor_property('transform_source_type', u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
local.set_editor_property('transform_type', u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
assert edit.connect_material_expressions(world, '', local, '')
time = node(u.MaterialExpressionTime, -640, 130)
density = node(u.MaterialExpressionScalarParameter, -640, 210)
density.set_editor_property('parameter_name', 'AirDensity')
density.set_editor_property('default_value', 0.)

projection = node(u.MaterialExpressionVectorParameter, -640, 310)
projection.set_editor_property('parameter_name', 'AirProjection')
projection.set_editor_property('default_value', u.LinearColor(1., 0., 1., 0.))
profile = node(u.MaterialExpressionVectorParameter, -640, 480)
profile.set_editor_property('parameter_name', 'AirProfile')
profile.set_editor_property('default_value', u.LinearColor(.3, .24, .12, 2.))

custom = node(u.MaterialExpressionCustom, -260, 60)
custom.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1)
inputs = {'Pos': (local, ''), 'Seconds': (time, ''), 'Density': (density, ''),
          'Projection': (projection, 'RGB'), 'Profile': (profile, 'RGBA')}
pins = []
for pin_name in inputs:
    pin = u.CustomInput()
    pin.set_editor_property('input_name', pin_name)
    pins.append(pin)
custom.set_editor_property('inputs', pins)
custom.set_editor_property('code', Path(__file__).with_name('window_air.hlsl').read_text())
for pin_name, (source, output) in inputs.items():
    assert edit.connect_material_expressions(source, output, custom, pin_name), pin_name

# In a Volume material, Base Color is scattering albedo and Subsurface Color is extinction.
# Emissive stays disconnected so the directional key and its shadows still resolve the tracery.
albedo = node(u.MaterialExpressionConstant3Vector, -240, -130)
albedo.set_editor_property('constant', u.LinearColor(.88, .87, .85, 1.))
assert edit.connect_material_property(albedo, '', u.MaterialProperty.MP_BASE_COLOR)
assert edit.connect_material_property(custom, '', u.MaterialProperty.MP_SUBSURFACE_COLOR)
errors = edit.recompile_material(material)
assert not errors, errors
assert assets.save_loaded_asset(material, False), path
u.log('ASH_APERTURE_AIR_MATERIAL_OK')
