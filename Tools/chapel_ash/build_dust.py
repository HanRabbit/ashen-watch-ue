"""Editor commandlet: rebuild only the playable non-emissive volumetric dust material."""
from pathlib import Path
import unreal as u
asset = u.EditorAssetLibrary
folder='/Game/ThreePlayable/Atmosphere/Materials'; name='M_AW_SuspendedDust'
m=asset.load_asset(f'{folder}/{name}') if asset.does_asset_exist(f'{folder}/{name}') else u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
m.modify(); m.set_editor_property('material_domain', u.MaterialDomain.MD_VOLUME)
m.set_editor_property('blend_mode', u.BlendMode.BLEND_ADDITIVE)
l=u.MaterialEditingLibrary; l.delete_all_material_expressions(m)
def node(cls,x,y): return l.create_material_expression(m,cls,x,y)
wp=node(u.MaterialExpressionWorldPosition,-880,0)
xf=node(u.MaterialExpressionTransformPosition,-640,0)
xf.set_editor_property('transform_source_type',u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
xf.set_editor_property('transform_type',u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
assert l.connect_material_expressions(wp,'',xf,'')
tm=node(u.MaterialExpressionTime,-640,140); density=node(u.MaterialExpressionScalarParameter,-640,260)
density.set_editor_property('parameter_name','AirDensity'); density.set_editor_property('default_value',0.)
c=node(u.MaterialExpressionCustom,-260,60); c.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT1)
wake=node(u.MaterialExpressionVectorParameter,-640,410); wake.set_editor_property('parameter_name','HemOffset'); wake.set_editor_property('default_value',u.LinearColor(0,0,-.42,1))
inputs={'Pos':xf,'Seconds':tm,'Density':density,'Hem':wake}; pins=[]
for n in inputs:
    p=u.CustomInput(); p.set_editor_property('input_name',n);pins.append(p)
c.set_editor_property('inputs',pins);c.set_editor_property('code',Path(__file__).with_name('suspended_dust.hlsl').read_text())
for n,k in inputs.items(): assert l.connect_material_expressions(k,'',c,n)
albedo=node(u.MaterialExpressionConstant3Vector,-240,-130);albedo.set_editor_property('constant', u.LinearColor(.77,.76,.73,1))
assert l.connect_material_property(albedo,'',u.MaterialProperty.MP_BASE_COLOR)
assert l.connect_material_property(c,'',u.MaterialProperty.MP_SUBSURFACE_COLOR)
assert not l.recompile_material(m);assert asset.save_loaded_asset(m,False)
u.log('ASH_SUSPENDED_DUST_MATERIAL_OK')
