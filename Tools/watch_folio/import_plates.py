"""Run with UnrealEditor -ExecutePythonScript (the font importer requires initialized Slate)."""
from pathlib import Path
import unreal as u
src = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'SourceArt/watch_folio'
for n in ('T_FolioCuts', 'T_FolioInk'):
    t = u.AssetImportTask(); t.filename = str(src/(n+'.png')); t.destination_path='/Game/ThreePlayable/UI'; t.automated=True; t.replace_existing=True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); tex = u.load_asset(t.destination_path+'/'+n); assert tex
    tex.set_editor_property('lod_group', u.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('mip_gen_settings', u.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    tex.set_editor_property('never_stream',True); tex.set_editor_property('filter', u.TextureFilter.TF_TRILINEAR)
    assert u.EditorAssetLibrary.save_loaded_asset(tex, False)

t = u.AssetImportTask(); t.filename=str(src/'Serif/WatchRegister.otf'); t.destination_path='/Game/ThreePlayable/UI'; t.automated=True; t.replace_existing=True; t.factory=u.FontFileImportFactory()
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); face=u.load_asset(t.destination_path+'/WatchRegister'); assert isinstance(face,u.FontFace)
face.set_editor_property('loading_policy',u.FontLoadingPolicy.INLINE); assert u.EditorAssetLibrary.save_loaded_asset(face,False)
