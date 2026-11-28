"""Derive two cook-safe interior finishes from the existing authored stone. Reuse every source
transform/texture/parameter; only the two room envelopes modulate normal, colour and roughness."""
import unreal as u
A=u.EditorAssetLibrary;E=u.MaterialEditingLibrary;D='/Game/ThreePlayable/InteriorFinish';S='/Game/ThreePlayable/Scene/Materials/';P=u.MaterialProperty;T=u.CustomMaterialOutputType
sources=['MI_AW_Scene_Arch06_Ashlar','MI_AW_Scene_Arch07_RoughStone']
orig=[A.load_asset(S+n) for n in sources];parent=orig[0].get_editor_property('parent');assert parent==orig[1].get_editor_property('parent'),[i.get_editor_property('parent') for i in orig]
mp=D+'/M_AW_ShelteredStone';m=A.load_asset(mp) if A.does_asset_exist(mp) else A.duplicate_asset(parent.get_path_name().split('.')[0],mp);assert m
# On subsequent builds reuse the same branch around the immutable source graph rather than wrapping twice.
wp=E.create_material_expression(m,u.MaterialExpressionWorldPosition,2050,-1260) if not str(E.get_material_property_input_node(m,P.MP_NORMAL).get_editor_property('desc')).startswith('AW Sheltered') else None
if wp:
    def custom(label,code,ins,dim,x,y):
        a=E.create_material_expression(m,u.MaterialExpressionCustom,x,y);a.set_editor_property('description',label);a.set_editor_property('desc',label);args=[]
        for k,s,o in ins:
            p=u.CustomInput();p.set_editor_property('input_name',k);args.append(p)
        a.set_editor_property('inputs',args);a.set_editor_property('output_type',getattr(T,'CMOT_FLOAT'+str(dim)));a.set_editor_property('code',code)
        for k,s,o in ins:assert E.connect_material_expressions(s,o,a,k),k
        return a
    area=custom('AW Room contact zones','''float3 p=W*.01;float gate=saturate((3.10-abs(p.x))/.11)*saturate((4.16-abs(p.y-4.))/.12)*smoothstep(-.02,.09,p.z)*(1-smoothstep(3.16,3.42,p.z));
float ch=saturate((8.72-abs(p.x-22.))/.15)*saturate((5.72-abs(p.y+16.5))/.15)*smoothstep(.37,.49,p.z)*(1-smoothstep(6.3,7.1,p.z));
float u=p.x+p.y;float salt=.5+.23*sin(u*2.71+p.z*1.45)+.16*sin(3.87*p.z-u*1.26)+.10*sin(u*7.21+p.z*8.32);float low=1-smoothstep(.08,1.62,p.z-.45*ch);return float3(max(gate,ch),smoothstep(.17,.79,salt)*(.46+.54*low),ch);''',[('W',wp,'')],3,2380,-1320)
    # The AO scan is retained exactly; weaker normal slopes flatten worn faces, not the
    # geometry of mortar joints. Recesses keep more relief and are not whitened.
    ao=E.get_material_property_input_node(m,P.MP_AMBIENT_OCCLUSION);assert ao
    inputs=[('Zone',area,''),('AO',ao,E.get_material_property_input_node_output_name(m,P.MP_AMBIENT_OCCLUSION))]
    for prop,dim,key,code,y in [
       (P.MP_NORMAL,3,'normal','float w=Zone.x*lerp(.26,.76,Zone.y)*smoothstep(.37,.94,AO);return lerp(Orig,normalize(float3(Orig.xy*.28,max(.50,Orig.z))),w);',-1080),
       (P.MP_BASE_COLOR,3,'mineral','float w=Zone.x*Zone.y*smoothstep(.42,.95,AO);float l=dot(Orig,float3(.2126,.7152,.0722));float3 limestone=lerp(Orig,float3(1.04,1.0,.91)*(l*.78+.037),.63);return lerp(Orig,limestone,w);',-850),
       (P.MP_ROUGHNESS,1,'matte','return lerp(Orig,max(Orig,.91+.045*Zone.y),Zone.x*(.49+.48*Zone.y));',-660),
       (P.MP_SPECULAR,1,'interface','return lerp(Orig,Orig*.57,Zone.x*(.48+.47*Zone.y));',-500)]:
        src=E.get_material_property_input_node(m,prop);assert src
        n=custom('AW Sheltered '+key,code,[('Orig',src,E.get_material_property_input_node_output_name(m,prop)),*inputs],dim,2730,y);assert E.connect_material_property(n,'',prop)
else:u.log('AW Sheltered source already wrapped')
usage=u.MaterialUsage.MATUSAGE_NANITE;E.set_material_usage(m,usage);E.recompile_material(m);assert E.has_material_usage(m,usage);assert A.save_loaded_asset(m,False)
for original,name in zip(orig,sources):
    dst=D+'/'+name.replace('Scene_Arch','Room_Arch');i=A.load_asset(dst) if A.does_asset_exist(dst) else A.duplicate_asset(S+name,dst);E.set_material_instance_parent(i,m);E.update_material_instance(i);assert A.save_loaded_asset(i,False)
    assert i.get_editor_property('parent')==m
    for k in E.get_texture_parameter_names(parent):assert E.get_material_instance_texture_parameter_value(i,k)==E.get_material_instance_texture_parameter_value(original,k),k
u.log('ASH_SHELTERED_STONE_BUILT original_sources_preserved=2')
