import unreal
path = "/Game/Maps/Blockout"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if not unreal.EditorAssetLibrary.does_asset_exist(path):
    ok = les.new_level(path)
    unreal.log("MAKE_LEVEL new_level -> %s" % ok)
else:
    unreal.log("MAKE_LEVEL exists")
les.save_current_level()
unreal.log("MAKE_LEVEL saved %s" % les.get_current_level().get_path_name() if hasattr(les, "get_current_level") else "MAKE_LEVEL saved")
