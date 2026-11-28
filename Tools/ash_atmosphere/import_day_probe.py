"""Import the source-free neutral Web sky for ThreePlayable diffuse light and wet reflections."""
from pathlib import Path
import unreal as u
root=Path(u.Paths.project_dir()).resolve(); t=u.AssetImportTask(); t.filename=str(root/'SourceArt/three/weather/AshDayProbe.hdr'); t.destination_path='/Game/ThreePlayable/Atmosphere/Textures'; t.automated=True;t.save=True;t.replace_existing=True
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]);cube=u.load_asset(t.destination_path+'/AshDayProbe');assert isinstance(cube,u.TextureCube),cube
assert not cube.get_editor_property('srgb')
u.log('ASH_DAYPROBE_OK')
