"""Cookable directional light function. Same wind frame and noise as the weather dome."""
from pathlib import Path
import unreal as u
here=Path(__file__).resolve().parent
L,A=u.MaterialEditingLibrary,u.EditorAssetLibrary
folder='/Game/ThreePlayable/Atmosphere/Materials'; name='M_AW_CloudPassage'
m=u.load_asset(folder+'/'+name) if A.does_asset_exist(folder+'/'+name) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
assert m
m.modify(); L.delete_all_material_expressions(m);m.set_editor_property('material_domain',u.MaterialDomain.MD_LIGHT_FUNCTION)
n=L.create_material_expression(m,u.MaterialExpressionCustom,0,0)
sky=(here.parent/'ash_atmosphere'/'weather_sky.hlsl').read_text(); lib,sep,_=sky.partition('}; DeckNoise N;');assert sep
n.set_editor_property('code',lib+sep+'\n'+(here/'ground_cover.hlsl').read_text());n.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT1)
d={}
for i,(k,t) in enumerate([('GroundPoint',u.MaterialExpressionWorldPosition),('Seconds',u.MaterialExpressionTime),('KeyDir',u.MaterialExpressionVectorParameter),('Cover',u.MaterialExpressionScalarParameter),('Strength',u.MaterialExpressionScalarParameter)]):
 v=L.create_material_expression(m,t,-420,i*96)
 if k in ('KeyDir','Cover','Strength'):
  v.set_editor_property('parameter_name',k);v.set_editor_property('default_value',u.LinearColor(-.7,-.32,.55,1) if k=='KeyDir' else (.75 if k=='Cover' else 1.))
 d[k]=v
pins=[]
for k in d:
 p=u.CustomInput();p.set_editor_property('input_name',k);pins.append(p)
n.set_editor_property('inputs',pins)
for k,v in d.items(): assert L.connect_material_expressions(v,'',n,k)
assert L.connect_material_property(n,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
assert not L.recompile_material(m);assert A.save_loaded_asset(m,False)
u.log('ASH_CLOUD_FUNCTION_SAVED')
