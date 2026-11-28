"""Build the gatehouse flags only. Reuse the Web scan already in the playable cook."""
from pathlib import Path
import unreal as u
A, L = u.EditorAssetLibrary, u.MaterialEditingLibrary
folder, name = '/Game/ThreePlayable/Gatehouse', 'M_AW_WebGateFlags'
scan = '/Game/ThreePlayable/Scene/Textures/Cinematic/worn_tile_floor/T_worn_tile_floor_'

def load(path):
    obj=A.load_asset(path)
    assert obj, path
    return obj

m=load(folder+'/'+name) if A.does_asset_exist(folder+'/'+name) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
m.modify(); L.delete_all_material_expressions(m)
def node(cls,x,y): return L.create_material_expression(m,cls,x,y)
def texture(path,kind,cls,x,y):
    n=node(cls,x,y); n.set_editor_property('texture',load(path)); n.set_editor_property('sampler_type',kind); return n
def connect(src,output,dest,pin): assert L.connect_material_expressions(src,output,dest,pin), pin
def prop(src,output,p): assert L.connect_material_property(src,output,p), p
def custom(code,inputs,out,x,y):
    n=node(u.MaterialExpressionCustom,x,y); pins=[]
    for k,_,_ in inputs:
        p=u.CustomInput();p.set_editor_property('input_name',k);pins.append(p)
    n.set_editor_property('inputs',pins);n.set_editor_property('code',code);n.set_editor_property('output_type',out)
    for k,expr,output in inputs: connect(expr,output,n,k)
    return n
def mask(source,channels,x,y):
    n=node(u.MaterialExpressionComponentMask,x,y)
    for c in 'rgba': n.set_editor_property(c,c in channels)
    connect(source,'',n,'');return n
S, P, O = u.MaterialSamplerType, u.MaterialProperty, u.CustomMaterialOutputType
stone=texture(scan+'diff',S.SAMPLERTYPE_COLOR,u.MaterialExpressionTextureSample,-1100,-440)
arm=texture(scan+'arm',S.SAMPLERTYPE_MASKS,u.MaterialExpressionTextureSample,-1100,-160)
normal=texture(scan+'nor',S.SAMPLERTYPE_NORMAL,u.MaterialExpressionTextureSample,-1100,470)
soil=texture('/Game/Textures/brown_mud_leaves_01/T_brown_mud_leaves_01_diff',S.SAMPLERTYPE_COLOR,u.MaterialExpressionTextureObject,-1100,165)
world=node(u.MaterialExpressionWorldPosition,-1100,300)
flags=custom(Path(__file__).with_name('gate_flags.hlsl').read_text(), [('Stone',stone,'RGB'),('ARM',arm,'RGB'),('World',world,''),('Soil',soil,'')],O.CMOT_FLOAT4,-530,-300)
prop(mask(flags,'rgb',-240,-340),'',P.MP_BASE_COLOR);prop(mask(flags,'a',-240,-120),'',P.MP_ROUGHNESS);prop(arm,'R',P.MP_AMBIENT_OCCLUSION)
# Existing normal is unflipped OpenGL +Y. Convert to the UE tangent convention here,
# not on the shared texture. Keep the normal under grazing light within a soft knee.
view=node(u.MaterialExpressionCameraVectorWS,-1100,790)
tangent=custom('float2 s=N.xy*float2(1,-1)/max(N.z,.01); float t=length(s); float k=lerp(.16,.90,1-smoothstep(.74,.93,AO)); float e=max(t-k,0); float p=1-smoothstep(.10,.48,abs(V.z)); return normalize(float3(s*(1-p*(e/(k+e))*(e/max(t,.0001))),1));', [('N',normal,'RGB'),('AO',arm,'R'),('V',view,'')],O.CMOT_FLOAT3,-490,470)
prop(tangent,'',P.MP_NORMAL)
spec=node(u.MaterialExpressionConstant,-270,680);spec.set_editor_property('r',.5);prop(spec,'',P.MP_SPECULAR)
use=u.MaterialUsage.MATUSAGE_NANITE; L.set_material_usage(m,use); L.recompile_material(m)
assert L.has_material_usage(m,use);assert A.save_loaded_asset(m,False)
u.log('ASH_GATE_FLAGS_MATERIAL_OK '+m.get_path_name())
