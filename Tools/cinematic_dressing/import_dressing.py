"""Import original Rodin PBR geometry into cookable packages. Never edit a map or overwrite an unknown source."""
from pathlib import Path
import hashlib
import json
import struct
import unreal as u

import os

ROOT = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
ASSETS = {
    'OssuaryBay': ('758e2a42-07a4-41ce-9837-9889c4f60a14', 100000),
    'QuireStalls': ('1205ea84-d27a-4683-80f3-8811615e5bbf', 85000),
    'ChoirTriptych': ('06f3d0d1-ebb4-4418-a711-b720a3e1354e', 65000),
    'CellarStillage': ('90114838-134f-4422-881e-0e524f128e60', 60000),
    'LinenAumbry': ('f09de27f-b4d8-4318-992a-8feb1a8cf3d7', 65000),
    'DawnBanner': ('d30ae75a-fd73-44c4-b582-384e77f4abbf', 165000),
    'WatchHoodShell': ('17c78027-c56f-4013-b9a2-2680a70081a3', 92003),
    'WatchLantern': ('f7db6f87-567f-4fb8-9a6b-d3d80336736a', 180000),
    'GreywackeCrest': ('0a63571e-bf73-4fcf-8717-b33c662ca91a', 400000),
    'RidgeCrag': ('40006dea-3cc1-4678-86d8-e7027d88c7f1', 340000),
    'ChoirSconce': ('f667bb3b-fc15-425b-90d3-0a4b9eeec909', 155000),
    'RidgeKeep': ('0bd1ac7f-0781-42af-85fa-023b8a46649b', 400000),
    'CoopersBench': ('98f99f0b-7de0-41be-b69c-3a8c6c24b946', 190000),
    'ChoirLectern': ('a652e369-f4c9-4bf9-9db0-5e74fa71ef6a', 210000),
}

def import_authored(name, generation, requested):
    source = ROOT/'SourceArt/cinematic_dressing'/(name+'.glb')
    folder = '/Game/ThreePlayable/CinematicDressing'
    package = folder+'/SM_'+name
    assets = u.EditorAssetLibrary
    raw = source.read_bytes(); sha = hashlib.sha256(raw).hexdigest()
    assert raw[:4] == b'glTF' and len(raw) == struct.unpack_from('<I',raw,8)[0]
    gltf = json.loads(raw[20:20+struct.unpack_from('<I',raw,12)[0]])
    prim, = gltf['meshes'][0]['primitives']; source_count=gltf['accessors'][prim['indices']]['count']//3
    assert source_count >= requested * .9 and 'TEXCOORD_0' in prim['attributes']
    m, = gltf['materials']; pbr=m['pbrMetallicRoughness']
    role_index = {'BaseColor':pbr['baseColorTexture']['index'], 'Normal':m['normalTexture']['index'], 'MetallicRoughness':pbr['metallicRoughnessTexture']['index']}
    if not assets.does_asset_exist(package):
        task=u.AssetImportTask(); task.filename=str(source); task.destination_path=folder+'/Source/'+name
        task.automated=True; task.replace_existing=True; task.save=True
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task]); assert task.imported_object_paths
        imported=[u.load_asset(path) for path in assets.list_assets(folder+'/Source/'+name)]; mesh,=[a for a in imported if isinstance(a,u.StaticMesh)]
        settings=mesh.get_editor_property('nanite_settings').copy(); settings.enabled=True
        settings.keep_percent_triangles=1.; settings.fallback_target=u.NaniteFallbackTarget.PERCENT_TRIANGLES
        settings.fallback_percent_triangles=1.; settings.fallback_relative_error=0.; settings.explicit_tangents=True
        mesh.set_editor_property('nanite_settings',settings); assets.set_metadata_tag(mesh,'AshSourceSHA256',sha)
        assert assets.save_loaded_asset(mesh,False) and assets.rename_asset(mesh.get_path_name(),package)
    mesh=u.load_asset(package); assert assets.get_metadata_tag(mesh,'AshSourceSHA256')==sha, 'Source changed: explicitly reimport before use.'
    assert mesh.get_editor_property('nanite_settings').enabled and mesh.get_num_triangles(0)>=source_count*.99
    assert len(mesh.static_materials)==1
    mat=mesh.static_materials[0].material_interface; assert mat and mat.get_path_name().startswith(folder)
    if name in {'OssuaryBay','CellarStillage','LinenAumbry','ChoirTriptych','QuireStalls'}:
        # Interchange's shared material is engine content. Persist the shader permutation
        # on this cooked project's MIC, or Metal reports default-material fallback.
        lib=u.MaterialEditingLibrary; usage=u.MaterialUsage.MATUSAGE_NANITE
        if not lib.has_material_usage(mat,usage):
            lib.set_material_usage_override(mat,usage,True,True); lib.update_material_instance(mat)
            assert assets.save_loaded_asset(mat,False)
        assert lib.has_material_usage(mat,usage),mat.get_path_name()
    textures={}
    for role, param in (('BaseColor','BaseColorTexture'),('Normal','NormalTexture'),('MetallicRoughness','MetallicRoughnessTexture')):
        t=u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(mat,param)
        assert isinstance(t,u.Texture2D) and t.get_path_name().startswith(folder), f'unbound source texture {param}'
        w,h=t.blueprint_get_size_x(),t.blueprint_get_size_y();assert min(w,h)>=1024
        assert bool(t.srgb)==(role=='BaseColor'), (role,t.srgb)
        textures[role]=dict(asset=t.get_path_name(),size=[w,h],srgb=bool(t.srgb),compression=str(t.compression_settings))
    b=mesh.get_bounding_box(); report=dict(source_sha256=sha,source_triangles=source_count,lod0_triangles=mesh.get_num_triangles(0),material=mat.get_path_name(),nanite=True, bounds_cm=[[b.min.x,b.min.y,b.min.z],[b.max.x,b.max.y,b.max.z]], textures=textures)
    report.update(asset=package, generation=generation)
    return report

report={}
for name,(generation, requested) in ASSETS.items():
    report[name]=import_authored(name, generation, requested)
    print('ASH_DRESSING_IMPORT_OK '+name+' '+json.dumps(report[name]), flush=True)
(ROOT/'Tools/cinematic_dressing/import-report.json').write_text(json.dumps(report,indent=2)+'\n')
