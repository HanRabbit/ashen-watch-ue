"""Cookable Bell Keeper relief. Import a single authored GLB; never load or save a level."""
from pathlib import Path
import hashlib
import json
import struct
import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
source = root/'SourceArt/cinematic_hero/BellKeeper.glb'
folder = '/Game/ThreePlayable/CinematicRelief'
package = folder+'/SM_BellKeeper'
assets = u.EditorAssetLibrary
raw = source.read_bytes(); sha = hashlib.sha256(raw).hexdigest()
assert raw[:4] == b'glTF' and len(raw) == struct.unpack_from('<I',raw,8)[0]
gltf = json.loads(raw[20:20+struct.unpack_from('<I',raw,12)[0]])
prim, = gltf['meshes'][0]['primitives']; source_count=gltf['accessors'][prim['indices']]['count']//3
assert source_count==180000 and 'TEXCOORD_0' in prim['attributes']
m, = gltf['materials']; pbr=m['pbrMetallicRoughness']
role_index = {'BaseColor':pbr['baseColorTexture']['index'], 'Normal':m['normalTexture']['index'], 'MetallicRoughness':pbr['metallicRoughnessTexture']['index']}
if not assets.does_asset_exist(package):
    task=u.AssetImportTask(); task.filename=str(source); task.destination_path=folder+'/Source'
    task.automated=True; task.replace_existing=True; task.save=True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task]); assert task.imported_object_paths
    imported=[u.load_asset(path) for path in assets.list_assets(folder+'/Source')]; mesh,=[a for a in imported if isinstance(a,u.StaticMesh)]
    settings=mesh.get_editor_property('nanite_settings').copy(); settings.enabled=True
    settings.keep_percent_triangles=1.; settings.fallback_target=u.NaniteFallbackTarget.PERCENT_TRIANGLES
    settings.fallback_percent_triangles=1.; settings.fallback_relative_error=0.; settings.explicit_tangents=True
    mesh.set_editor_property('nanite_settings',settings); assets.set_metadata_tag(mesh,'AshSourceSHA256',sha)
    assert assets.save_loaded_asset(mesh,False) and assets.rename_asset(mesh.get_path_name(),package)
mesh=u.load_asset(package); assert assets.get_metadata_tag(mesh,'AshSourceSHA256')==sha, 'Source changed: reimport the relief before using it.'
assert mesh.get_editor_property('nanite_settings').enabled and mesh.get_num_triangles(0)>=source_count*.99
assert len(mesh.static_materials)==1
mat=mesh.static_materials[0].material_interface; assert mat and mat.get_path_name().startswith(folder)
textures={}
for role, param in (('BaseColor','BaseColorTexture'),('Normal','NormalTexture'),('MetallicRoughness','MetallicRoughnessTexture')):
    t=u.MaterialEditingLibrary.get_material_instance_texture_parameter_value(mat,param)
    assert isinstance(t,u.Texture2D) and t.get_path_name().startswith(folder), f'unbound source texture {param}'
    w,h=t.blueprint_get_size_x(),t.blueprint_get_size_y();assert min(w,h)>=1024
    assert bool(t.srgb)==(role=='BaseColor'), (role,t.srgb)
    textures[role]=dict(asset=t.get_path_name(),size=[w,h],srgb=bool(t.srgb),compression=str(t.compression_settings))
b=mesh.get_bounding_box(); report=dict(source_sha256=sha,source_triangles=source_count,lod0_triangles=mesh.get_num_triangles(0),material=mat.get_path_name(),nanite=True, bounds_cm=[str(b.min),str(b.max)], textures=textures)
(root/'Tools/cinematic_relief/import-report.json').write_text(json.dumps(report,indent=2)+'\n');print('ASH_RELIEF_IMPORT_OK '+json.dumps(report),flush=True)
