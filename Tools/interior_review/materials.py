"""Local materials: embossed fuel with a live burn input, soot and lime with no emissive term, and flowing hearth flame."""
from pathlib import Path
import unreal as u
R=Path(u.Paths.project_dir()).resolve();D='/Game/ThreePlayable/InteriorFinish';A=u.EditorAssetLibrary;E=u.MaterialEditingLibrary;AT=u.AssetToolsHelpers.get_asset_tools();P=u.MaterialProperty;S=u.MaterialSamplerType;T=u.CustomMaterialOutputType
for name in ['T_ChoirSmoke','T_Fireback','T_LimeFringe','T_FuelBed']:
    t=u.AssetImportTask();t.filename=str(R/'SourceArt/interior_finish'/(name+'.png'));t.destination_path=D;t.automated=True;t.replace_existing=True;AT.import_asset_tasks([t]);o=A.load_asset(D+'/'+name);assert o;o.set_editor_property('srgb',False);o.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS);A.save_loaded_asset(o,False)
def material(name):
    path=D+'/'+name;m=A.load_asset(path) if A.does_asset_exist(path) else AT.create_asset(name,D,u.Material,u.MaterialFactoryNew());m.modify();E.delete_all_material_expressions(m);return m
def node(cls,x,y):return E.create_material_expression(m,cls,x,y)
def con(a,out,b,k):assert E.connect_material_expressions(a,out,b,k),k
def prop(n,p,out=''):assert E.connect_material_property(n,out,p),p
def expr(label,code,args,dim,x,y):
    a=node(u.MaterialExpressionCustom,x,y);pins=[]
    for key,_,_ in args:
        i=u.CustomInput();i.set_editor_property('input_name',key);pins.append(i)
    for k,v in [('description',label),('inputs',pins),('code',code),('output_type',getattr(T,'CMOT_FLOAT'+str(dim)))]:a.set_editor_property(k,v)
    for k,o,ch in args:con(o,ch,a,k)
    return a
def scalar(name,val,x,y):
    a=node(u.MaterialExpressionScalarParameter,x,y);a.set_editor_property('parameter_name',name);a.set_editor_property('default_value',val);return a
def vec(name,v,x,y):
    a=node(u.MaterialExpressionVectorParameter,x,y);a.set_editor_property('parameter_name',name);a.set_editor_property('default_value',u.LinearColor(*v));return a
def texture(name,x,y,param=False):
    t=node(u.MaterialExpressionTextureSampleParameter2D if param else u.MaterialExpressionTextureSample,x,y);t.set_editor_property('texture',A.load_asset(D+'/'+name));t.set_editor_property('sampler_type',S.SAMPLERTYPE_MASKS)
    if param:t.set_editor_property('parameter_name','HistoryMask')
    return t
def end():E.recompile_material(m);assert A.save_loaded_asset(m,False)
m=material('M_AW_MasonryHistory');m.set_editor_property('material_domain',u.MaterialDomain.MD_DEFERRED_DECAL);m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
wp=node(u.MaterialExpressionWorldPosition,-1050,-80);ctr=vec('OriginCm',[0,0,0,1],-1050,90);axis=vec('Mapping',[0,1,.012,.012],-1050,260); # XY axis + inverse full width and height
uv=expr('Gravity-aligned wall coordinates','float3 d=W.xyz-O.xyz;return float2(.5+dot(d.xy,F.xy)*F.z,.5-d.z*F.w);',[('W',wp,''),('O',ctr,'RGB'),('F',axis,'RGBA')],2,-740,0);stamp=texture('T_ChoirSmoke',-480,0,True);con(uv,'',stamp,'UVs');strength=scalar('Amount',.4,-440,220);alpha=expr('Preserve underlying stone','return Mask*Amt;',[('Mask',stamp,'R'),('Amt',strength,'')],1,-190,170);prop(alpha,P.MP_OPACITY);prop(vec('DepositTint',[.025,.02,.017,1],-180,0),P.MP_BASE_COLOR);prop(scalar('DryRoughness',.94,-180,345),P.MP_ROUGHNESS);end()
m=material('M_AW_BankedCoals');m.set_editor_property('blend_mode',u.BlendMode.BLEND_MASKED);m.set_editor_property('opacity_mask_clip_value',.12)
w=node(u.MaterialExpressionWorldPosition,-1200,-170);uv=expr('Single fuel bed in measured firebox','return float2((W.x+292.)/40.,(W.y-395.)/90.);',[('W',w,'')],2,-970,-190);fuel=texture('T_FuelBed',-700,-220);con(uv,'',fuel,'UVs');prop(fuel,P.MP_OPACITY_MASK,'A');prop(scalar('CharRoughness',.94,-200,135),P.MP_ROUGHNESS);prop(scalar('CharSpecular',.15,-200,210),P.MP_SPECULAR)
ash=expr('Powder against porous charcoal','return lerp(float3(.007,.005,.004),float3(.104,.087,.071),A*A)*(0.6+.4*H);',[('A',fuel,'G'),('H',fuel,'B')],3,-290,-260);prop(ash,P.MP_BASE_COLOR)
tm=node(u.MaterialExpressionTime,-700,237);burn=scalar('Burn',0,-700,340);emit=expr('Hot seams under cooling ash, unscaled by exposure','float t=H*B*(.84+.16*sin(S*1.4+P.y*.21+P.x*.13));return float3(.98*t*t,.23*t*t*t,.021*t*t*t*t)*2.1;',[('H',fuel,'R'),('S',tm,''),('B',burn,''),('P',w,'')],3,-270,-70);prop(emit,P.MP_EMISSIVE_COLOR);end()
m=material('M_AW_DraftFlame');m.set_editor_property('blend_mode',u.BlendMode.BLEND_ADDITIVE);m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT);m.set_editor_property('two_sided',True)
uv=node(u.MaterialExpressionTextureCoordinate,-880,-160);tm=node(u.MaterialExpressionTime,-880,10);w=node(u.MaterialExpressionWorldPosition,-880,150);heat=expr('Rising, separating flame tongues',Path(__file__).with_name('draft.hlsl').read_text(),[('UV',uv,''),('Seconds',tm,''),('World',w,'')],1,-570,-200);gain=scalar('Intensity',1,-555,-10);alpha=scalar('Opacity',1,-555,115)
e=expr('Amber rim / pale heart','return I*float3(1.4+.85*H,.16+.80*H*H,.009+.22*H*H*H);',[('H',heat,''),('I',gain,'')],3,-225,-190);a=expr('Soft extinction to zero','return .65*H*A;',[('H',heat,''),('A',alpha,'')],1,-225,75);prop(e,P.MP_EMISSIVE_COLOR);prop(a,P.MP_OPACITY);end();u.log('ASH_INTERIOR_FINISH_BUILT')
