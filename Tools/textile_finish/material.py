"""Build the actual playable Warden material. One skinned draw; textile and hardware are masked per pixel."""
from pathlib import Path
import unreal as u
R=Path(u.Paths.project_dir()).resolve(); A=u.EditorAssetLibrary; L=u.MaterialEditingLibrary; AT=u.AssetToolsHelpers.get_asset_tools()
D='/Game/ThreePlayable/Characters/VeiledWarden/AW_VeiledWarden'; TD=D+'/Textures/Finish'; S=u.MaterialSamplerType; P=u.MaterialProperty; T=u.CustomMaterialOutputType
mp=D+'/Materials/M_UmberWatchcloth';m=A.load_asset(mp) if A.does_asset_exist(mp) else AT.create_asset('M_UmberWatchcloth',D+'/Materials',u.Material,u.MaterialFactoryNew());m.modify();L.delete_all_material_expressions(m);m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_CLOTH);m.set_editor_property('used_with_skeletal_mesh',True);m.set_editor_property('two_sided',True)
def node(cls,x,y): return L.create_material_expression(m,cls,x,y)
def connect(s,out,d,key): assert L.connect_material_expressions(s,out,d,key),key
def prop(s,out,key): assert L.connect_material_property(s,out,key),key
def custom(label,code,ins,channels,x,y):
    n=node(u.MaterialExpressionCustom,x,y);pins=[]
    for k,_,_ in ins:
        p=u.CustomInput();p.set_editor_property('input_name',k);pins.append(p)
    n.set_editor_property('inputs',pins);n.set_editor_property('code',code);n.set_editor_property('description',label);n.set_editor_property('output_type',getattr(T,'CMOT_FLOAT'+str(channels)))
    for k,s,o in ins:connect(s,o,n,k)
    return n
def tex(path,kind,x,y):
    obj=A.load_asset(path); assert obj,path
    t=node(u.MaterialExpressionTextureSample,x,y);t.set_editor_property('texture',obj);t.set_editor_property('sampler_type',kind);return t
for name in ['T_WardenYarn','T_WardenTailoring','T_WardenSeams']:
    task=u.AssetImportTask();task.filename=str(R/'SourceArt/characters/warden/textile'/(name+'.png'));task.destination_path=TD;task.automated=True;task.replace_existing=True;task.save=False;AT.import_asset_tasks([task]);o=A.load_asset(TD+'/'+name); assert o
    o.set_editor_property('srgb',False);o.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_BC7);assert A.save_loaded_asset(o,False)
base=tex(D+'/Textures/texture_diffuse',S.SAMPLERTYPE_COLOR,-1200,-400);norm=tex(D+'/Textures/texture_normal',S.SAMPLERTYPE_NORMAL,-1200,-160);orm=tex(D+'/Textures/texture_metallic-texture_roughness',S.SAMPLERTYPE_MASKS,-1200,100);cut=tex(TD+'/T_WardenTailoring',S.SAMPLERTYPE_LINEAR_COLOR,-1200,320);yarn=tex(TD+'/T_WardenYarn',S.SAMPLERTYPE_LINEAR_COLOR,-960,630)
uv=node(u.MaterialExpressionTextureCoordinate,-1220,660);uv.set_editor_property('u_tiling',5.8);uv.set_editor_property('v_tiling',5.8);connect(uv,'',yarn,'UVs')
seams=tex(TD+'/T_WardenSeams',S.SAMPLERTYPE_LINEAR_COLOR,-1190,520)
ins=[('Base',base,'RGB'),('Cut',cut,'RGB'),('Yarn',yarn,'B'),('Sew',seams,'RGBA')]
color=custom('Dyed yarn, compression and wear','float fibre=clamp((Yarn-.35)*2.15,-.55,.56); float drape=(Sew.b-.5)*1.1; float3 shade=Base*(.85+fibre+drape)*(1+.13*Cut.b)+float3(.009,.005,.003)*Cut.b; shade=lerp(shade,Base*1.34+float3(.025,.013,.007),Sew.a*.92);return lerp(Base,shade,Cut.r);',ins,3,-430,-450);prop(color,'',P.MP_BASE_COLOR)
normal=custom('Combine yarn and sculpted fold slopes','float2 slope=N.xy/max(N.z,.08); float2 twill=(Yarn.rg*2-1); float weight=Cut.r*(1-.44*Cut.b); return normalize(float3(slope+weight*(.80*twill+1.20*(Macro.rg*2-1)),1));',[('N',norm,'RGB'),('Cut',cut,'RGB'),('Yarn',yarn,'RGB'),('Macro',seams,'RGB')],3,-400,-200);prop(normal,'',P.MP_NORMAL)
rough=custom('Dry warp, burnished edges','return lerp(Old,clamp(.81+.17*R-.065*Cut.b,.77,.99),Cut.r);',[('Old',orm,'G'),('Cut',cut,'RGB'),('R',yarn,'A')],1,-400,0);prop(rough,'',P.MP_ROUGHNESS)
metal=custom('Preserve hardware only','return Metal*(1-Cut);',[('Metal',orm,'B'),('Cut',cut,'R')],1,-400,180);prop(metal,'',P.MP_METALLIC)
spec=custom('Reduce the bare dielectric lobe in the yarn','return lerp(.24,.10,Cut);',[('Cut',cut,'R')],1,-400,330);prop(spec,'',P.MP_SPECULAR)
tint=custom('Dye-tinted scattered fibre light','return max(Base*float3(1.30,1.23,1.20),float3(.006,.004,.003));',[('Base',color,'')],3,-155,470);prop(tint,'',P.MP_SUBSURFACE_COLOR)
fibre=custom('Cloth BRDF only on the fabric','return Cut.r*(.47+.16*Yarn-.23*Cut.b);',[('Cut',cut,'RGB'),('Yarn',yarn,'B')],1,-400,660);bridge=u.AshWoolMaterialBridge;assert bridge.connect_custom_data0(m,fibre,'');assert bridge.get_custom_data0_input_node(m)==fibre
# Explicit LOD on the vertex stage; use the existing static atlas, not a temporal
# ripple or displacement on the camera vector. Mesh skinning supplies the moving normal.
vt=tex(TD+'/T_WardenTailoring',S.SAMPLERTYPE_LINEAR_COLOR,-1200,930);vt.set_editor_property('mip_value_mode',u.TextureMipValueMode.TMVM_MIP_LEVEL);vt.set_editor_property('const_mip_value',1)
vn=node(u.MaterialExpressionVertexNormalWS,-760,1110)
wpo=custom('Restrained physical drape in world centimetres','return N*(clamp((G*255.-128.)/127.,-1.,1.)*.6);',[('N',vn,''),('G',vt,'G')],3,-400,968);prop(wpo,'',P.MP_WORLD_POSITION_OFFSET)
L.recompile_material(m);assert A.save_loaded_asset(m,False)
mesh=A.load_asset(D+'/SkeletalMeshes/AW_VeiledWarden');slots=list(mesh.materials);assert len(slots)==1
if slots[0].material_interface!=m:
    slots[0].material_interface=m;mesh.set_editor_property('materials',slots);assert A.save_loaded_asset(mesh,False)
assert mesh.materials[0].material_interface==m
u.log('ASH_WARDEN_TEXTILE_OK slot=0 scanned_yarn=1 masked_cloth=1 skinned_relief_mm=6')
