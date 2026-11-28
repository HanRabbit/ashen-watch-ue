"""Two drawable material instances from the original Hyper3D PBR textures; no mesh/level edits."""
from pathlib import Path
import unreal as u
A,L=u.EditorAssetLibrary,u.MaterialEditingLibrary
F='/Game/ThreePlayable/DistantScenery/Materials'; root='/Game/ThreePlayable/CinematicDressing/Source'
def asset(name,kind,factory):
    path=F+'/'+name
    return u.load_asset(path) if A.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,F,kind,factory())
m=asset('M_AW_RidgeWeather',u.Material,u.MaterialFactoryNew);m.modify();L.delete_all_material_expressions(m)
for k in ('used_with_instanced_static_meshes','used_with_nanite'):m.set_editor_property(k,True)
def node(c,x,y,**kw):
    n=L.create_material_expression(m,c,x,y)
    for k,v in kw.items(): n.set_editor_property(k,v)
    return n
def wire(n,ch,d,pin):assert L.connect_material_expressions(n,ch,d,pin),(n,d,pin)
def out(n,ch,p):assert L.connect_material_property(n,ch,p),p
orig=u.load_asset(root+'/RidgeCrag/RidgeCrag/Materials/model'); assert orig
maps=[('BaseColorTexture',u.MaterialSamplerType.SAMPLERTYPE_COLOR),('NormalTexture',u.MaterialSamplerType.SAMPLERTYPE_NORMAL),('MetallicRoughnessTexture',u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)]
tex=[node(u.MaterialExpressionTextureSampleParameter2D,-750,-300+i*175,parameter_name=k,texture=L.get_material_instance_texture_parameter_value(orig,k),sampler_type=t) for i,(k,t) in enumerate(maps)]
wp=node(u.MaterialExpressionWorldPosition,-790,355); normal=node(u.MaterialExpressionVertexNormalWS,-790,530); up=node(u.MaterialExpressionComponentMask,-560,530,b=True);wire(normal,'',up,'')
kind=node(u.MaterialExpressionScalarParameter,-570,645,parameter_name='IsKeep',default_value=0.)
entries={'WorldCm':(wp,''),'FaceUp':(up,''),'Base':(tex[0],'RGB'),'IsKeep':(kind,'')};pins=[]
for key in entries:
    p=u.CustomInput();p.set_editor_property('input_name',key);pins.append(p)
finish=node(u.MaterialExpressionCustom,-180,120,inputs=pins,code=Path(__file__).with_name('ridge_finish.hlsl').read_text(),output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
for key,(n,ch) in entries.items():wire(n,ch,finish,key)
out(finish,'',u.MaterialProperty.MP_BASE_COLOR);out(tex[1],'RGB',u.MaterialProperty.MP_NORMAL)
rough=node(u.MaterialExpressionLinearInterpolate,-180,375,const_a=.48,const_b=.97);wire(tex[2],'G',rough,'Alpha');out(rough,'',u.MaterialProperty.MP_ROUGHNESS)
out(node(u.MaterialExpressionConstant,-190,490,r=.28),'',u.MaterialProperty.MP_SPECULAR)
assert not L.recompile_material(m);assert A.save_loaded_asset(m,False)
for name,is_keep in [('RidgeCrag',0.),('RidgeKeep',1.)]:
    inst=asset('MI_AW_'+name+'Weather',u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew);inst.modify();L.set_material_instance_parent(inst,m)
    src=u.load_asset(f'{root}/{name}/{name}/Materials/model');assert src
    for k,_ in maps:
        t=L.get_material_instance_texture_parameter_value(src,k);assert t and f'/{name}/{name}/Textures/' in t.get_path_name(); L.set_material_instance_texture_parameter_value(inst,k,t); assert L.get_material_instance_texture_parameter_value(inst,k)==t
    L.set_material_instance_scalar_parameter_value(inst,'IsKeep',is_keep); assert L.get_material_instance_scalar_parameter_value(inst,'IsKeep')==is_keep;assert A.save_loaded_asset(inst,False)
u.log('ASH_RIDGE_WEATHER_READY')
