"""Run with UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript -script=<this file>.
Creates a separate ThreeOriginal level; never loads or saves Blockout.
"""
import json
import os
from pathlib import Path
import unreal as ue

source = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())) / 'SourceArt/three'
level = '/Game/Maps/ThreeOriginal'
assets = ue.EditorAssetLibrary
editor = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)


def verify_mesh(mesh, meta):
    # The Three world uses -Z for north. Interchange converts glTF (x,y,z) -> UE (x,z,y)*100.
    bounds = mesh.get_bounding_box()
    for key in ('min', 'max'):
        x, y, z = meta['box'][key]
        actual = getattr(bounds, key)
        if max(abs(a-b) for a, b in zip((actual.x, actual.y, actual.z), (100*x, 100*z, 100*y))) > 1:
            raise ValueError(f'{mesh.get_name()}: {key} bounds mismatch: {actual} vs {(x,z,y)} m')
    if any(not slot.material_interface for slot in mesh.static_materials):
        raise ValueError(f'{mesh.get_name()}: missing imported material')


def import_layer(name):
    meta = json.loads((source / f'{name}.json').read_text())
    folder = f'/Game/ThreeOriginal/{name}'
    def meshes():
        return [a for p in assets.list_assets(folder) if isinstance(a := assets.load_asset(p), ue.StaticMesh)] if assets.does_directory_exist(folder) else []
    found = meshes()
    reimport = name in os.environ.get('AW_REIMPORT_LAYERS', '').split(',')
    if not found or reimport:
        task = ue.AssetImportTask()
        task.filename = str(source / f'{name}.glb')
        task.destination_path = folder
        task.automated = True
        task.replace_existing = reimport
        task.save = True
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        found = meshes()
    if len(found) != 1:
        raise ValueError(f'{folder}: expected one multi-material mesh, got {len(found)}')
    # This is a geometry reference: avoid a decimated Nanite fallback on targets
    # where Nanite is unavailable, especially on thin railings and roof trim.
    settings = found[0].get_editor_property('nanite_settings')
    if settings.enabled:
        settings = settings.copy()
        settings.enabled = False
        found[0].set_editor_property('nanite_settings', settings)
        if not assets.save_loaded_asset(found[0], only_if_is_dirty=False):
            raise RuntimeError(f'Cannot persist LOD settings: {folder}')
    count = found[0].get_num_triangles(0)
    ue.log(f'THREE_GEOMETRY {name}: source={meta["triangles"]} UE_LOD0={count}')
    # Static mesh builds may cull degenerate source triangles, not whole objects.
    if not 0.99 * meta['triangles'] <= count <= meta['triangles']:
        raise ValueError(f'{name}: unexpected LOD0 triangle count {count}')
    verify_mesh(found[0], meta)
    return found[0]


layers = {name: import_layer(name) for name in ('well', 'landmarks', 'floors', 'architecture', 'furniture')}
if assets.does_asset_exist(level):
    if not editor.load_level(level):
        raise RuntimeError(f'Cannot load {level}')
elif not editor.new_level(level):
    raise RuntimeError(f'Cannot create {level}')

existing = {a.get_actor_label(): a for a in actors.get_all_level_actors()}
zero = ue.Vector(0, 0, 0)
for name, mesh in layers.items():
    label = f'Three_{name}'
    actor = existing.get(label)
    if not actor:
        actor = actors.spawn_actor_from_class(ue.StaticMeshActor, zero)
        actor.static_mesh_component.set_static_mesh(mesh)
    actor.set_actor_label(label)
    if actor.static_mesh_component.static_mesh != mesh:
        raise ValueError(f'{label}: unexpected mesh')

# Neutral daylight for checking source geometry, not the final M3 lighting grade.
for cls, label, rotation in [(ue.DirectionalLight, 'Three_Sun', ue.Rotator(0, -42, -32)),
                             (ue.SkyAtmosphere, 'Three_Atmosphere', ue.Rotator()),
                             (ue.SkyLight, 'Three_SkyLight', ue.Rotator())]:
    if label not in existing:
        a = actors.spawn_actor_from_class(cls, zero, rotation)
        a.set_actor_label(label)
        if cls in (ue.SkyLight, ue.DirectionalLight):
            a.light_component.set_mobility(ue.ComponentMobility.MOVABLE)
        if cls == ue.SkyLight:
            a.light_component.set_editor_property('real_time_capture', True)

camera = existing.get('Three_ReferenceCamera') or actors.spawn_actor_from_class(
    ue.CameraActor, ue.Vector(-935, -2650, 175), ue.Rotator(0, 7.14, 24.0))
camera.set_actor_label('Three_ReferenceCamera')
camera.set_editor_property('auto_activate_for_player', ue.AutoReceiveInput.PLAYER0)
ue.get_editor_subsystem(ue.UnrealEditorSubsystem).set_level_viewport_camera_info(camera.get_actor_location(), camera.get_actor_rotation())
if not editor.save_current_level():
    raise RuntimeError(f'Cannot save {level}')
ue.log('THREE_SLICE_OK: ' + ', '.join(f'{k}: {v.get_path_name()}' for k,v in layers.items()))
