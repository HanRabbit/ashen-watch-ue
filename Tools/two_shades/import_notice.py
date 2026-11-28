from pathlib import Path
import unreal as u
A,L=u.EditorAssetLibrary,u.MaterialEditingLibrary
src=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'SourceArt/watch_folio/duty'; folder='/Game/ThreePlayable/DutyNotice'
for n in ('T_BellSection','T_DutyNotice','T_DutyNotice_N'):
    t=u.AssetImportTask();t.filename=str(src/(n+'.png'));t.destination_path=folder;t.automated=True;t.replace_existing=True;u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]);tex=A.load_asset(folder+'/'+n);assert tex
    if n=='T_BellSection':
        tex.lod_group=u.TextureGroup.TEXTUREGROUP_UI;tex.compression_settings=u.TextureCompressionSettings.TC_EDITOR_ICON;tex.never_stream=True
    if n.endswith('_N'):tex.compression_settings=u.TextureCompressionSettings.TC_NORMALMAP;tex.srgb=False
    assert A.save_loaded_asset(tex,False)
name='M_DutyNotice'; m=A.load_asset(folder+'/'+name) if A.does_asset_exist(folder+'/'+name) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew());m.modify();L.delete_all_material_expressions(m)
for i,(n,typ,p) in enumerate([('T_DutyNotice',u.MaterialSamplerType.SAMPLERTYPE_COLOR,u.MaterialProperty.MP_BASE_COLOR),('T_DutyNotice_N',u.MaterialSamplerType.SAMPLERTYPE_NORMAL,u.MaterialProperty.MP_NORMAL)]):
    node=L.create_material_expression(m,u.MaterialExpressionTextureSample,-360,-280+i*260);node.texture=A.load_asset(folder+'/'+n);node.sampler_type=typ;assert L.connect_material_property(node,'RGB',p)
for i,(val,prop) in enumerate([(.93,u.MaterialProperty.MP_ROUGHNESS),(.19,u.MaterialProperty.MP_SPECULAR)]):
    node=L.create_material_expression(m,u.MaterialExpressionConstant,-340,260+i*100);node.r=val;assert L.connect_material_property(node,'',prop)
L.set_material_usage(m,u.MaterialUsage.MATUSAGE_NANITE);L.recompile_material(m);assert A.save_loaded_asset(m,False);u.log('ASH_DUTY_PLATE_IMPORTED')
