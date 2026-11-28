"""Author a ground-level volume from the existing non-emissive volume graph."""
from pathlib import Path
import unreal as u
A,L=u.EditorAssetLibrary,u.MaterialEditingLibrary
folder='/Game/ThreePlayable/Atmosphere/Materials/'
out=folder+'M_AW_ArcadeAir'
m=u.load_asset(out) if A.does_asset_exist(out) else A.duplicate_asset(folder+'M_AW_ApertureAir',out)
assert m and m.get_editor_property('material_domain')==u.MaterialDomain.MD_VOLUME
m.modify(); nodes=L.get_material_expressions(m)
custom,=[n for n in nodes if isinstance(n,u.MaterialExpressionCustom)]
custom.modify();custom.set_editor_property('code',Path(__file__).with_name('ground_drift.hlsl').read_text())
color,=[n for n in nodes if isinstance(n,u.MaterialExpressionConstant3Vector)]; color.modify();color.set_editor_property('constant',u.LinearColor(.77,.82,.86,1.))
assert not L.recompile_material(m);assert A.save_loaded_asset(m,False)
u.log('ASH_ARCADE_AIR_SAVED')
