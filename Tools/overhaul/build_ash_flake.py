"""Author M_AW_AshFlake: a lit translucent ash/dust mote for UAshAshFallComponent.

Volumetric-directional translucency lighting so each flake is lit by the real sun,
moon, fires and lantern (including their shadows through the translucency volume),
never emissive. Rerunnable; never opens or saves a level.
  UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript -script=Tools/overhaul/build_ash_flake.py -unattended -NullRHI
"""
from pathlib import Path
import unreal as u
A, L = u.EditorAssetLibrary, u.MaterialEditingLibrary
folder, name = '/Game/ThreePlayable/Atmosphere/Materials', 'M_AW_AshFlake'
path = f'{folder}/{name}'
if A.does_asset_exist(path):
    m = u.load_asset(path)
    for e in L.get_material_expressions(m):
        L.delete_material_expression(m, e)
else:
    m = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
m.modify()
for k, v in [('blend_mode', u.BlendMode.BLEND_TRANSLUCENT), ('shading_model', u.MaterialShadingModel.MSM_DEFAULT_LIT),
             ('two_sided', True), ('translucency_lighting_mode', u.TranslucencyLightingMode.TLM_VOLUMETRIC_DIRECTIONAL),
             ('used_with_instanced_static_meshes', True), ('used_with_nanite', False)]:
    m.set_editor_property(k, v)
for k, v in [('enable_responsive_aa', True), ('translucency_pass', u.MaterialTranslucencyPass.MTP_AFTER_DOF)]:
    try: m.set_editor_property(k, v)
    except Exception as e: u.log_warning(f'ASH_FLAKE skip {k}: {e}')

def node(cls, x, y):
    return L.create_material_expression(m, cls, x, y)
tint = node(u.MaterialExpressionVectorParameter, -900, -200)
tint.set_editor_property('parameter_name', 'Tint'); tint.set_editor_property('default_value', u.LinearColor(.17, .16, .15, 1))
opacity = node(u.MaterialExpressionScalarParameter, -900, 120)
opacity.set_editor_property('parameter_name', 'Opacity'); opacity.set_editor_property('default_value', .35)
uv = node(u.MaterialExpressionTextureCoordinate, -900, 0)
# Keep each flake's tone and silhouette stable as its instance transform moves.
seed = node(u.MaterialExpressionPerInstanceRandom, -900, 260)
shape = node(u.MaterialExpressionCustom, -600, 40)
shape.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1)
shape.set_editor_property('code', Path(__file__).with_name('ash_flake.hlsl').read_text())
pins = []
for n in ('UV', 'Seed'):
    p = u.CustomInput(); p.set_editor_property('input_name', n); pins.append(p)
shape.set_editor_property('inputs', pins)
assert L.connect_material_expressions(uv, '', shape, 'UV')
assert L.connect_material_expressions(seed, '', shape, 'Seed')
# Fade near the lens so nothing pops against the camera; fade out with depth too.
fade = node(u.MaterialExpressionDepthFade, -600, 260)
fade.set_editor_property('fade_distance_default', 25.0)
cam = node(u.MaterialExpressionCameraPositionWS, -900, 420)
wp = node(u.MaterialExpressionWorldPosition, -900, 520)
near = node(u.MaterialExpressionCustom, -600, 460)
near.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT1)
near.set_editor_property('code', 'float d=length(W-C); return smoothstep(60.0,160.0,d)*(1.0-smoothstep(400.0,580.0,d));')
pins = []
for n in ('W', 'C'):
    p = u.CustomInput(); p.set_editor_property('input_name', n); pins.append(p)
near.set_editor_property('inputs', pins)
assert L.connect_material_expressions(wp, '', near, 'W')
assert L.connect_material_expressions(cam, '', near, 'C')
mul1 = node(u.MaterialExpressionMultiply, -350, 100)
assert L.connect_material_expressions(shape, '', mul1, 'A') and L.connect_material_expressions(opacity, '', mul1, 'B')
mul2 = node(u.MaterialExpressionMultiply, -200, 160)
assert L.connect_material_expressions(mul1, '', mul2, 'A') and L.connect_material_expressions(near, '', mul2, 'B')
mul3 = node(u.MaterialExpressionMultiply, -60, 220)
assert L.connect_material_expressions(mul2, '', mul3, 'A') and L.connect_material_expressions(fade, '', mul3, 'B')
# Per-flake albedo spread: charred near-black flakes next to paler grey ones.
shade = node(u.MaterialExpressionCustom, -350, -200)
shade.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
shade.set_editor_property('code', 'return T * lerp(0.55, 1.25, frac(S * 7.31));')
pins = []
for n in ('T', 'S'):
    p = u.CustomInput(); p.set_editor_property('input_name', n); pins.append(p)
shade.set_editor_property('inputs', pins)
assert L.connect_material_expressions(tint, '', shade, 'T')
assert L.connect_material_expressions(seed, '', shade, 'S')
assert L.connect_material_property(shade, '', u.MaterialProperty.MP_BASE_COLOR)
rough = node(u.MaterialExpressionConstant, -200, 360); rough.set_editor_property('r', 1.0)
assert L.connect_material_property(rough, '', u.MaterialProperty.MP_ROUGHNESS)
assert L.connect_material_property(mul3, '', u.MaterialProperty.MP_OPACITY)
errs = L.recompile_material(m); assert not errs, errs
assert A.save_loaded_asset(m, False)
u.log('ASH_FLAKE_MATERIAL_OK')
