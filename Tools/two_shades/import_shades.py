"""Two cooked materials: real Tripo PBR for both casts; soft instanced airborne filaments."""
from pathlib import Path
import os
import unreal as u
A,L,T=u.EditorAssetLibrary,u.MaterialEditingLibrary,u.AssetToolsHelpers.get_asset_tools();out='/Game/ThreePlayable/TwoShades'; P=u.MaterialProperty; E=u.CustomMaterialOutputType
src='/Game/ThreePlayable/Characters/TripoAshWraith/tripo_node_98de760c-ac9c-453c-b2be-b4509b500492_'
def new(name):
 global m
 m=A.load_asset(out+'/'+name) if A.does_asset_exist(out+'/'+name) else T.create_asset(name,out,u.Material,u.MaterialFactoryNew());m.modify();L.delete_all_material_expressions(m)
def node(t,x,y):return L.create_material_expression(m,t,x,y)
def param(k,v,x,y):
 n=node(u.MaterialExpressionScalarParameter,x,y);n.set_editor_property('parameter_name',k);n.set_editor_property('default_value',v);return n
def prop(n,p,o=''):assert L.connect_material_property(n,o,p),str(p)
def custom(c,pins,typ,x,y):
 n=node(u.MaterialExpressionCustom,x,y);ps=[]
 for k,_,_ in pins:p=u.CustomInput();p.set_editor_property('input_name',k);ps.append(p)
 n.set_editor_property('inputs',ps);n.set_editor_property('code',c);n.set_editor_property('output_type',typ)
 for k,b,o in pins:assert L.connect_material_expressions(b,o,n,k),k
 return n
def tex(s,kind,x,y):
 n=node(u.MaterialExpressionTextureSample,x,y);n.texture=A.load_asset(src+s);assert n.texture;n.sampler_type=kind;return n
def save(use):L.set_material_usage(m,use);L.recompile_material(m);assert A.save_loaded_asset(m,False)
# Set ASH_GREY_CLOTH_ONLY=1 to author just the suspended variant without resaving
# either previously cooked shared material. Both cloths retain the same PBR graph.
only=os.getenv('ASH_GREY_CLOTH_ONLY')=='1'
for name in (['M_TripoSuspension'] if only else ['M_TripoVigil','M_TripoSuspension']):
 new(name);m.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED)
 alb=tex('BaseColor',u.MaterialSamplerType.SAMPLERTYPE_COLOR,-850,-350);normal=tex('Normal_Bake',u.MaterialSamplerType.SAMPLERTYPE_NORMAL,-530,150);prop(normal,P.MP_NORMAL,'RGB');kind=param('Soot',0,-830,-160);a=param('Presence',1,-830,250);uv=node(u.MaterialExpressionTextureCoordinate,-830,520);rim=node(u.MaterialExpressionFresnel,-805,-530);cue=param('Warning',0,-850,-710)
 rgb=custom('float v=dot(A,float3(.28,.55,.17)); return lerp(A*.26+v*float3(.71,.79,.82)+.009, A*float3(.23,.205,.197)+float3(.010,.009,.009),K);',[('A',alb,'RGB'),('K',kind,'')],E.CMOT_FLOAT3,-450,-300);prop(rgb,P.MP_BASE_COLOR)
 em=custom('float key=sqrt(max(.001,dot(A,float3(.27,.57,.16))));return lerp(float3(.026,.039,.047),float3(.014,.009,.009),K)*(.20+key)+pow(saturate(F),.72)*lerp(float3(.11,.15,.17),float3(.15,.099,.077),K)*(.60+Q*1.38);',[('A',alb,'RGB'),('K',kind,''),('F',rim,''),('Q',cue,'')],E.CMOT_FLOAT3,-420,-580);prop(em,P.MP_EMISSIVE_COLOR)
 prop(param('DryWeave',.91,-340,480),P.MP_ROUGHNESS);prop(param('ClothSpecular',.22,-340,610),P.MP_SPECULAR)
 mask=custom('float b=.44+.23*sin(U.y*48+3*sin(U.x*30))+.12*sin(U.x*89+U.y*53)+.16*sqrt(saturate(A.r));return saturate((V-b)*7+.45);',[('U',uv,''),('V',a,''),('A',alb,'RGB')],E.CMOT_FLOAT1,-360,190);prop(mask,P.MP_OPACITY_MASK)
 if name=='M_TripoSuspension':
  rest=node(u.MaterialExpressionPreSkinnedPosition,-870,860); floor=param('RestFloor',0,-870,965); inv=param('InvHeight',.01,-870,1045)
  switch=node(u.MaterialExpressionPreviousFrameSwitch,-640,1130)
  for i,(k,pin) in enumerate([('HemFlow','Current Frame'),('LastHemFlow','Previous Frame')]):
   v=node(u.MaterialExpressionVectorParameter,-860,1170+i*100);v.set_editor_property('parameter_name',k);assert L.connect_material_expressions(v,'',switch,pin)
  drift=custom(Path(__file__).with_name('suspended_hem.hlsl').read_text(),[('Rest',rest,''),('HMin',floor,''),('InvH',inv,''),('Flow',switch,'')],E.CMOT_FLOAT3,-275,845);prop(drift,P.MP_WORLD_POSITION_OFFSET)
 save(u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
if not only:
 new('M_CinderVeil');m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT);m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT);m.set_editor_property('two_sided',True)
 uv=node(u.MaterialExpressionTextureCoordinate,-970,-250);seed=node(u.MaterialExpressionPerInstanceRandom,-970,0);t=node(u.MaterialExpressionTime,-970,205);op=param('Opacity',.45,-970,380);kind=param('Layer',0,-970,550)
 alpha=custom('''float2 p=2*U-1; float h=p.y; float ph=S*19.+T*.58; float fade=saturate(1-dot(p,p));float x=p.x+.24*sin(3.1*h+ph)+.12*sin(h*6.4-ph*.7);float w=.16+.11*(.5+.5*sin(ph*.9+4*h));float strand=exp(-x*x/(w*w));float echo=exp(-pow((x+.20*sin(3*h-ph)+.19)/.10,2));float torn=.58+.42*sin(7.*h+ph+1.7*sin(5.*x-ph));float mote=exp(-9*dot(p,p));if(K>1.5){float strokeAlpha=.78*exp(-36*p.x*p.x)+.38*exp(-190*pow(p.x-.45,2));return Op*strokeAlpha*(.87+.13*cos(3.14*h));}return Op*fade*fade*lerp((strand*.76+.27*echo)*(.23+.77*torn*torn),mote,K);''',[('U',uv,''),('S',seed,''),('T',t,''),('K',kind,''),('Op',op,'')],E.CMOT_FLOAT1,-560,-160)
 life=node(u.MaterialExpressionPerInstanceCustomData,-480,270);life.set_editor_property('data_index',0);life.set_editor_property('const_default_value',1.0)
 coverage=custom('return A*B;',[('A',alpha,''),('B',life,'')],E.CMOT_FLOAT1,-340,40)
 fade=node(u.MaterialExpressionDepthFade,-240,-120);fade.set_editor_property('fade_distance_default',22);assert L.connect_material_expressions(coverage,'',fade,'');prop(fade,P.MP_OPACITY)
 col=node(u.MaterialExpressionVectorParameter,-340,180);col.set_editor_property('parameter_name','Tint');col.set_editor_property('default_value',u.LinearColor(.31,.37,.39,1));prop(col,P.MP_EMISSIVE_COLOR);save(u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
u.log('ASH_TRIPO_CLOTH_READY')
