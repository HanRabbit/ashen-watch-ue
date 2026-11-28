"""Reconstitute the clear-quarry glass fragment that glTF export cannot store. No original assets/maps are saved."""
from pathlib import Path
import unreal as u
A=u.EditorAssetLibrary; ML=u.MaterialEditingLibrary
root='/Game/ThreePlayable/CinematicChapel'; name='M_AW_QuarryGlass'; path=root+'/'+name
source=u.load_asset('/Game/ThreeOriginal/landmarks/landmarks/Materials/landmarks_2');assert source
if not A.does_directory_exist(root): A.make_directory(root)
if not A.does_asset_exist(path): mat=u.AssetToolsHelpers.get_asset_tools().create_asset(name,root,u.Material,u.MaterialFactoryNew())
else: mat=u.load_asset(path)
assert isinstance(mat,u.Material)
ML.delete_all_material_expressions(mat);mat.set_editor_property('two_sided',True);mat.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_THIN_TRANSLUCENT)
mat.set_editor_property('translucency_lighting_mode',u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)

def node(cls,x,y,**props):
 n=ML.create_material_expression(mat,cls,x,y);assert n
 for k,v in props.items():n.set_editor_property(k,v)
 return n

def wire(a,ch,b,pin): assert ML.connect_material_expressions(a,ch,b,pin),(a,ch,b,pin)
def out(a,ch,prop): assert ML.connect_material_property(a,ch,prop),(a,ch,prop)
def scalar(v,x,y):return node(u.MaterialExpressionConstant,x,y,r=v)
def tex(param,typ,x,y):
 t=ML.get_material_instance_texture_parameter_value(source,param);assert t and t.get_path_name().startswith('/Game/ThreeOriginal/landmarks')
 return node(u.MaterialExpressionTextureSample,x,y,texture=t,sampler_type=typ)
uv=node(u.MaterialExpressionTextureCoordinate,-1400,-350)
base=tex('BaseColorTexture',u.MaterialSamplerType.SAMPLERTYPE_COLOR,-1200,-600);rough=tex('MetallicRoughnessTexture',u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,-1200,0);normal=tex('NormalTexture',u.MaterialSamplerType.SAMPLERTYPE_NORMAL,-1200,310)
for n in (base,rough,normal):wire(uv,'',n,'UVs')
tint=node(u.MaterialExpressionConstant3Vector,-900,-730,constant=u.LinearColor(.30947,.37124,.42869,1))
colour=node(u.MaterialExpressionMultiply,-580,-620);wire(base,'RGB',colour,'A');wire(tint,'',colour,'B');out(colour,'',u.MaterialProperty.MP_BASE_COLOR)
# Normal sampled only once. Preserve the actual blue-grey blown-glass finish rather than painting an emissive sky.
flat=node(u.MaterialExpressionConstant3Vector,-825,465,constant=u.LinearColor(0,0,1,1));blend=node(u.MaterialExpressionLinearInterpolate,-570,310,const_alpha=.44);wire(flat,'',blend,'A');wire(normal,'RGB',blend,'B');out(blend,'',u.MaterialProperty.MP_NORMAL)
out(rough,'G',u.MaterialProperty.MP_ROUGHNESS);out(scalar(.42,-310,210),'',u.MaterialProperty.MP_SPECULAR)
# Web fragment: clear face-on, richer at grazing angles; the cloudy quarries are less transparent.
# The soldered cames are *different* masked geometry and continue casting real shadows.
fres=node(u.MaterialExpressionFresnel,-1140,570,exponent=3.,base_reflect_fraction=0.)
edge=node(u.MaterialExpressionMultiply,-795,580,const_b=.19);wire(fres,'',edge,'A');
film=node(u.MaterialExpressionSmoothStep,-830,805,const_min=.43,const_max=.67);wire(rough,'G',film,'Value');fog=node(u.MaterialExpressionMultiply,-610,690,const_b=.17);wire(film,'',fog,'A')
fade=node(u.MaterialExpressionAdd,-380,580);wire(edge,'',fade,'A');wire(fog,'',fade,'B');opacity=node(u.MaterialExpressionAdd,-135,590,const_b=.25);wire(fade,'',opacity,'A');
# Non-repeating optical thickness; no emission, refraction pass or new translucent layers.
pin=u.CustomInput();pin.set_editor_property('input_name','Coord')
absorption=node(u.MaterialExpressionCustom,-500,1010,inputs=[pin],code=Path(__file__).with_name('quarry_absorption.hlsl').read_text(),output_type=u.CustomMaterialOutputType.CMOT_FLOAT1)
wire(uv,'',absorption,'Coord');total=node(u.MaterialExpressionAdd,120,625);wire(opacity,'',total,'A');wire(absorption,'',total,'B');out(total,'',u.MaterialProperty.MP_OPACITY)
# Keep the original optical thickness, roughness, normal and lead. Use thin-sheet
# transmission rather than adding colour to the background with an emissive decal.
wp=node(u.MaterialExpressionWorldPosition,-1130,1250); pins=[]
for key in ('Pos','Thickness'):
    p=u.CustomInput();p.set_editor_property('input_name',key);pins.append(p)
pigment=node(u.MaterialExpressionCustom,-190,1100,inputs=pins,code=Path(__file__).with_name('west_grisaille.hlsl').read_text(),output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
wire(wp,'',pigment,'Pos');wire(absorption,'',pigment,'Thickness')
sheet=node(u.MaterialExpressionThinTranslucentMaterialOutput,90,1020);wire(pigment,'',sheet,'TransmittanceColor')
assert not ML.recompile_material(mat);assert A.save_loaded_asset(mat,False)
print('ASH_QUARRY_GLASS_READY '+mat.get_path_name(),flush=True)
