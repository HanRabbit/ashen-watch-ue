"""Rebuild the playable-only direction-space cloud deck. No level is opened or saved."""
from pathlib import Path
import unreal as u
folder='/Game/ThreePlayable/Atmosphere/Materials'; name='M_AshWeatherSky'
mat=u.load_asset(folder+'/'+name) if u.EditorAssetLibrary.does_asset_exist(folder+'/'+name) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
l=u.MaterialEditingLibrary
for k,v in [('shading_model',u.MaterialShadingModel.MSM_UNLIT),('two_sided',True),('is_sky',True)]:mat.set_editor_property(k,v)
# Edit the existing custom node in-place: a Director CDO can already hold the material.
custom=l.get_material_property_input_node(mat,u.MaterialProperty.MP_EMISSIVE_COLOR)
existing_inverse=isinstance(custom,u.MaterialExpressionEyeAdaptationInverse)
if existing_inverse:
    custom=next(n for n in l.get_material_expressions(mat) if isinstance(n,u.MaterialExpressionCustom))
if custom is not None and not isinstance(custom,u.MaterialExpressionCustom):
    raise RuntimeError('Unexpected sky graph; refusing to replace a different material')
if custom is None:
    custom=l.create_material_expression(mat,u.MaterialExpressionCustom,0,0)
    custom.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    colors={'Zenith':(.38,.45,.52),'Horizon':(.60,.65,.70),'Ground':(.08,.08,.06),'Lit':(.60,.66,.71),'Dark':(.19,.22,.27),'KeyColor':(.78,.83,.86),'KeyDirection':(-.58,-.42,.68),'Weather':(.85,.15,0),'Disc':(0,0,.25)}
    inputs={}
    for i,(n,rgb) in enumerate(colors.items()):
        node=l.create_material_expression(mat,u.MaterialExpressionVectorParameter,-680,i*130)
        node.set_editor_property('parameter_name',n);node.set_editor_property('default_value',u.LinearColor(*rgb,1.));inputs[n]=node
    inputs['ViewRay']=l.create_material_expression(mat,u.MaterialExpressionCameraVectorWS,-680,-150)
    inputs['Seconds']=l.create_material_expression(mat,u.MaterialExpressionTime,-680,-270)
    pins=[]
    for k in inputs:
        pin=u.CustomInput();pin.set_editor_property('input_name',k);pins.append(pin)
    custom.set_editor_property('inputs',pins)
    for k,n in inputs.items():assert l.connect_material_expressions(n,'',custom,k),k
    assert l.connect_material_property(custom,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
mat.modify()
custom.modify()
custom.set_editor_property('code',(Path(__file__).with_name('weather_sky.hlsl')).read_text())
if not existing_inverse:
    # The disc/sky are authored as display radiance. An indoor-adapted camera
    # must not turn blue-black night clouds white. Leave the calibrated dusk unchanged.
    weather=next(n for n in l.get_material_expressions(mat) if isinstance(n,u.MaterialExpressionVectorParameter) and str(n.get_editor_property('parameter_name'))=='Weather')
    inverse=l.create_material_expression(mat,u.MaterialExpressionEyeAdaptationInverse,300,0)
    assert l.connect_material_expressions(custom,'',inverse,'LightValueInput')
    assert l.connect_material_expressions(weather,'B',inverse,'AlphaInput')
    assert l.connect_material_property(inverse,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
errs=l.recompile_material(mat); assert not errs,errs
assert u.EditorAssetLibrary.save_loaded_asset(mat,False)
u.log('ASH_WEATHER_MATERIAL_OK')
