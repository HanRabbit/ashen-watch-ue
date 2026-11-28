"""Persist usage bits for runtime-swapped Nanite materials before cooking. Does not alter reference assets."""
import unreal as u
A=u.EditorAssetLibrary; M=u.MaterialEditingLibrary; usage=u.MaterialUsage.MATUSAGE_NANITE
ROOT='/Game/ThreePlayable'; LOCAL=ROOT+'/NaniteBindings'; fixed=set()

def material(src):
    path=src.get_path_name().split('.')[0]
    if path.startswith('/Game/ThreeOriginal/'):
        target=LOCAL+path[5:]; src=u.load_asset(target) if A.does_asset_exist(target) else A.duplicate_asset(path,target)
        assert src, target
    assert src.get_path_name().startswith(ROOT+'/'), src.get_path_name()
    if src.get_path_name() not in fixed:
        if isinstance(src,u.MaterialInstanceConstant):
            M.set_material_usage_override(src,usage,True,True)
            M.update_material_instance(src)
        elif isinstance(src,u.Material):
            M.set_material_usage(src,usage); M.recompile_material(src)
        else: raise ValueError(src)
        assert M.has_material_usage(src,usage),src.get_path_name()
        assert A.save_loaded_asset(src,False);fixed.add(src.get_path_name())
    return src

for group in ('Scene/Nanite','DistantScenery/KeepCut','CinematicDressing','CinematicRelief','CinematicHero'):
    for p in A.list_assets(ROOT+'/'+group,recursive=True):
        data=A.find_asset_data(p)
        if str(data.asset_class_path.asset_name)!='StaticMesh':continue
        mesh=u.load_asset(p)
        if not mesh.get_editor_property('nanite_settings').enabled:continue
        for i,slot in enumerate(mesh.static_materials):
            old=slot.material_interface; new=material(old)
            if old!=new:mesh.set_material(i,new)
        assert A.save_loaded_asset(mesh,False)
for p in A.list_assets(ROOT+'/Scene/Materials'):
    m=u.load_asset(p)
    if isinstance(m,(u.Material,u.MaterialInstanceConstant)): material(m)
print('ASH_NANITE_MATERIALS_OK count='+str(len(fixed)),flush=True)
