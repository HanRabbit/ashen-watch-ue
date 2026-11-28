"""Idempotently add the four hinge-pivoted Three doors to an existing ThreePlayable map.

Run with UnrealEditor-Cmd -run=pythonscript. This script never creates or saves a
different map. Set AW_DOORS_REIMPORT=1 to replace the imported mesh/material assets;
AW_DOORS_VERIFY=1 performs the same placement/readback checks without importing or saving.
"""
import json
import os
from pathlib import Path
import sys
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))

MAP = '/Game/Maps/ThreePlayable'
ASSET_ROOT = '/Game/ThreePlayable'
MESH_DIR = ASSET_ROOT + '/Doors/StaticMeshes'
SOURCE = Path(ue.Paths.project_dir()).resolve() / 'SourceArt/three/doors'
SPEC = json.loads((SOURCE / 'doors.json').read_text())
VERIFY_ONLY = os.environ.get('AW_DOORS_VERIFY') == '1'
REIMPORT = os.environ.get('AW_DOORS_REIMPORT') == '1'

asset = ue.EditorAssetLibrary
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
unreal_editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def tags_of(actor):
    return [str(tag) for tag in actor.tags]


def yaw_delta(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def mesh_path(door):
    return f'{MESH_DIR}/SM_AW_Door_{door["id"]}'


def missing_meshes():
    return [door for door in SPEC['doors'] if not asset.does_asset_exist(mesh_path(door))]


def import_glb():
    task = ue.AssetImportTask()
    task.filename = str(SOURCE / SPEC['glb'])
    task.destination_path = ASSET_ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, 'Interchange imported no door assets from Doors.glb')


def load_meshes():
    meshes = {}
    for door in SPEC['doors']:
        path = mesh_path(door)
        mesh = ue.load_asset(path)
        require(isinstance(mesh, ue.StaticMesh), 'Missing StaticMesh: ' + path)
        settings = mesh.get_editor_property('nanite_settings').copy()
        if settings.enabled and not VERIFY_ONLY:
            settings.enabled = False
            mesh.set_editor_property('nanite_settings', settings)
            require(asset.save_loaded_asset(mesh, False), 'Cannot persist non-Nanite door mesh: ' + path)
        require(not mesh.get_editor_property('nanite_settings').enabled, 'Door mesh must not use Nanite: ' + path)
        count = mesh.get_num_triangles(0)
        source_count = door['triangles']
        require(0.99 * source_count <= count <= source_count,
                f'{door["id"]}: UE LOD0 {count} differs from source {source_count}')
        bounds = mesh.get_bounding_box()
        for actual, expected in zip((bounds.min, bounds.max), (door['ueBoxCm']['min'], door['ueBoxCm']['max'])):
            drift = max(abs(v - expected[i]) for i, v in enumerate((actual.x, actual.y, actual.z)))
            require(drift < 1.0, f'{door["id"]}: hinge-local bounds drift {drift} cm')
        slots = list(mesh.static_materials)
        require(len(slots) == len(door['materials']), f'{door["id"]}: wrong material slot count')
        require(all(slot.material_interface for slot in slots), f'{door["id"]}: empty material slot')
        for slot, expected in zip(slots, door['materials']):
            require(slot.material_interface.get_name().startswith(expected['name']),
                    f'{door["id"]}: material slot {slot.material_interface.get_name()} != {expected["name"]}')
        meshes[door['id']] = mesh
    return meshes


def find_unique_tagged(all_actors, tag):
    matches = [actor for actor in all_actors if tag in tags_of(actor)]
    require(len(matches) <= 1, f'Duplicate actor tag {tag}: {len(matches)} actors')
    return matches[0] if matches else None


def set_tags(actor, door):
    managed = ('AW_Door_', 'AW_OpenYaw=')
    kept = [tag for tag in tags_of(actor) if not tag.startswith(managed)]
    actor.tags = kept + door['tags']


def place_actor(actor, door, mesh):
    tag = door['actorTag']
    actor.set_actor_label(tag)
    actor.set_actor_location(ue.Vector(*door['actorLocationCm']), False, False)
    actor.set_actor_rotation(ue.Rotator(0.0, 0.0, door['closedYawDeg']), False)
    component = actor.static_mesh_component
    require(component is not None, f'{tag}: missing StaticMeshComponent')
    component.set_mobility(ue.ComponentMobility.MOVABLE)
    component.set_static_mesh(mesh)
    set_tags(actor, door)


def verify_actor(actor, door, mesh):
    tag = door['actorTag']
    require(isinstance(actor, ue.StaticMeshActor), f'{tag}: wrong actor class')
    require(actor.get_actor_label() == tag, f'{tag}: wrong editor label')
    expected_tags = set(door['tags'])
    require(expected_tags.issubset(set(tags_of(actor))), f'{tag}: missing runtime actor tags {expected_tags}')
    component = actor.static_mesh_component
    require(component.mobility == ue.ComponentMobility.MOVABLE, f'{tag}: component is not Movable')
    require(component.static_mesh == mesh, f'{tag}: wrong StaticMesh')
    location = actor.get_actor_location()
    for actual, expected in zip((location.x, location.y, location.z), door['actorLocationCm']):
        require(abs(actual - expected) < 0.1, f'{tag}: actor location drift')
    require(yaw_delta(actor.get_actor_rotation().yaw, door['closedYawDeg']) < 0.01,
            f'{tag}: closed actor yaw does not include hinge orientation')
    ue.log(f'THREE_DOOR {tag}: {door["triangles"]} tris, closed={door["closedYawDeg"]:.3f}, '
           f'open={door["openYawDeltaDeg"]:+.3f}')


require(SPEC.get('version') == 1, 'Unsupported doors.json version')
require(SPEC['source']['commit'] == 'a7de377916c5c39f15acfefe524a07599197eacd', 'doors.json source is not a7de377')
require(len(SPEC.get('doors', [])) == 4, 'doors.json must contain exactly four leaves')
require(asset.does_asset_exist(MAP), f'Existing map required: {MAP}')
require((SOURCE / SPEC['glb']).is_file(), 'Missing ' + str(SOURCE / SPEC['glb']))

if not VERIFY_ONLY and (REIMPORT or missing_meshes()):
    import_glb()
meshes = load_meshes()

require(level.load_level(MAP), f'Cannot load existing map {MAP}')
world = unreal_editor.get_editor_world()
require(world.get_path_name().split('.')[0] == MAP, f'Unexpected editor world: {world.get_path_name()}')

all_actors = list(actors.get_all_level_actors())
for door in SPEC['doors']:
    actor = find_unique_tagged(all_actors, door['actorTag'])
    if actor is None:
        require(not VERIFY_ONLY, f'Missing tagged actor {door["actorTag"]}')
        actor = actors.spawn_actor_from_class(
            ue.StaticMeshActor, ue.Vector(*door['actorLocationCm']), ue.Rotator(0.0, 0.0, door['closedYawDeg']))
        require(actor is not None, f'Cannot spawn {door["actorTag"]}')
        all_actors.append(actor)
    if not VERIFY_ONLY:
        place_actor(actor, door, meshes[door['id']])
    verify_actor(actor, door, meshes[door['id']])

managed = [actor for actor in actors.get_all_level_actors()
           if any(tag.startswith(('AW_Door_', 'AW_OpenYaw=')) for tag in tags_of(actor))]
require(len(managed) == 4, f'Expected four managed door actors, found {len(managed)}')

if not VERIFY_ONLY:
    require(level.save_current_level(), f'Cannot save existing map {MAP}')
ue.log('THREE_DOORS_OK ' + MAP + (' (readback)' if VERIFY_ONLY else ' (saved)'))
