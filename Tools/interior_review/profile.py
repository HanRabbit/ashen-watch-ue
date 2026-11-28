from pathlib import Path
import unreal as u
R=Path(u.Paths.project_dir()).resolve();D='/Game/ThreePlayable/InteriorFinish';t=u.AssetImportTask();t.filename=str(R/'SourceArt/interior_finish/IES_FrostedChimney.ies');t.destination_path=D;t.automated=True;t.replace_existing=True;t.save=True;u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]);p=u.EditorAssetLibrary.load_asset(D+'/IES_FrostedChimney');assert isinstance(p,u.TextureLightProfile);u.log('ASH_GLASS_IES_OK multiplier='+str(p.get_editor_property('texture_multiplier')))
