"""Create ThreePlayable once, then update only its play mode/start, never ThreeOriginal."""
import unreal as ue

src, dst = '/Game/Maps/ThreeOriginal', '/Game/Maps/ThreePlayable'
assets = ue.EditorAssetLibrary
levels = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
mode = ue.load_class(None, '/Script/AshenWatch.AshPlayMode')
if not mode: raise ValueError('Build AshenWatchEditor before creating the playable level')
if not assets.does_asset_exist(dst):
    # Map packages cannot be duplicated via EditorAssetLibrary. Save the loaded source
    # world to a new package without first making (or saving) changes to ThreeOriginal.
    if not levels.load_level(src): raise RuntimeError('Missing reference level')
    world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
    if not ue.EditorLoadingAndSavingUtils.save_map(world, dst): raise RuntimeError('Could not copy reference world')
if not levels.load_level(dst): raise RuntimeError('Missing playable level')
world = ue.get_editor_subsystem(ue.UnrealEditorSubsystem).get_editor_world()
if world.get_path_name().split('.')[0] != dst: raise RuntimeError('Refusing to change another world')
settings = world.get_world_settings(); settings.modify(); settings.set_editor_property('default_game_mode',mode)
seen = actors.get_all_level_actors()
for cam in [a for a in seen if isinstance(a,ue.CameraActor)]:
    cam.set_editor_property('auto_activate_for_player', ue.AutoReceiveInput.DISABLED)
starts = [a for a in seen if isinstance(a,ue.PlayerStart)]
if not starts:
    start = actors.spawn_actor_from_class(ue.PlayerStart, ue.Vector(0,550,95),ue.Rotator(0,0,-90))
    start.set_actor_label('Ashen_GatehouseStart')
if not levels.save_current_level(): raise RuntimeError('Could not save playable level')
ue.log('ASH_PLAYABLE_OK: '+world.get_path_name())
