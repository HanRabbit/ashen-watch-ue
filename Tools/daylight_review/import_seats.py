"""Import only the two small daylight-leak seals. No map or original mesh is saved."""
from pathlib import Path
import unreal as u
project=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())); folder='/Game/ThreePlayable/Gatehouse'; name='SM_GateWindowShoulders';asset=u.EditorAssetLibrary
t=u.AssetImportTask();t.filename=str(project/'Saved/CinematicGeometry/GateShoulders.glb');t.destination_path='/Game/__GateShouldersStaging';t.automated=True;t.replace_existing=True;t.save=False
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]);mesh,=[a for s in t.imported_object_paths if isinstance(a:=u.load_asset(s),u.StaticMesh)]
mat=u.load_asset('/Game/ThreePlayable/Scene/Materials/MI_AW_Scene_Arch07_RoughStone');assert mat and len(mesh.static_materials)==1
mesh.set_material(0,mat); assert mesh.get_num_triangles(0)>200
path=folder+'/'+name
if asset.does_asset_exist(path):assert asset.delete_asset(path)
assert asset.rename_asset(mesh.get_path_name(),path); assert asset.save_loaded_asset(mesh,False)
if asset.does_directory_exist(t.destination_path): asset.delete_directory(t.destination_path)
u.log('ASH_WINDOW_SHOULDERS_OK')
