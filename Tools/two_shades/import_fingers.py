"""Only import the grey-only hand bind; original animations, textures and black shade stay untouched."""
from pathlib import Path
import unreal as u
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())); dest='/Game/ThreePlayable/TwoShades/GreyHands';name='SK_TripoGreyHands';A=u.EditorAssetLibrary
t=u.AssetImportTask();t.filename=str(root/'SourceArt/TwoShades'/f'{name}.fbx');t.destination_path=dest;t.destination_name=name;t.automated=True;t.replace_existing=True;t.save=True
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); mesh=A.load_asset(f'{dest}/{name}'); assert isinstance(mesh,u.SkeletalMesh),t.imported_object_paths
print('ASH_GREY_FINGERS_IMPORTED',mesh.get_path_name(),t.imported_object_paths)
