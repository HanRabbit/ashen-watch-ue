"""Add the day-time interactive prop visuals to the existing ThreePlayable map.

This is deliberately not a level builder. It requires /Game/Maps/ThreePlayable,
imports source assets into /Game/ThreePlayable, and never creates, copies, or
loads a different map. Set AW_DAY_PROPS_REIMPORT=1 to reimport all source GLB
assets. Set AW_DAY_PROPS_VERIFY=1 for a read-only placement/readback check.
"""
import json
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))

MAP = '/Game/Maps/ThreePlayable'
ASSET_ROOT = '/Game/ThreePlayable'
# Interchange creates this folder from the GLB/source name on first import.
MESH_DIR = ASSET_ROOT + '/DayProps/StaticMeshes'
SOURCE = Path(ue.Paths.project_dir()).resolve() / 'SourceArt/three/day-props'
SPEC = json.loads((SOURCE / 'day-props.json').read_text())
VERIFY_ONLY = os.environ.get('AW_DAY_PROPS_VERIFY') == '1'
REIMPORT = os.environ.get('AW_DAY_PROPS_REIMPORT') == '1'

asset = ue.EditorAssetLibrary
level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
unreal_editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def tags_of(actor):
    return [str(tag) for tag in actor.tags]


def mesh_path(group):
    return f'{MESH_DIR}/{group["meshAsset"]}'


def missing_meshes():
    return [group for group in SPEC['groups'] if not asset.does_asset_exist(mesh_path(group))]


def import_glb():
    task = ue.AssetImportTask()
    task.filename = str(SOURCE / SPEC['glb'])
    task.destination_path = ASSET_ROOT
    task.automated = True
    task.replace_existing = True
    task.save = True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, 'Interchange imported no day-prop assets from DayProps.glb')


def disable_nanite(mesh):
    settings = mesh.get_editor_property('nanite_settings').copy()
    if settings.enabled and not VERIFY_ONLY:
        settings.enabled = False
        mesh.set_editor_property('nanite_settings', settings)
        require(asset.save_loaded_asset(mesh, False), 'Cannot persist non-Nanite prop mesh: ' + mesh.get_name())
    require(not mesh.get_editor_property('nanite_settings').enabled,
            'Prop mesh must not use Nanite: ' + mesh.get_name())


def verify_mesh(mesh, group):
    disable_nanite(mesh)
    count = mesh.get_num_triangles(0)
    source_count = group['triangles']
    require(0.99 * source_count <= count <= source_count,
            f'{group["id"]}: UE LOD0 {count} differs from source {source_count}')
    bounds = mesh.get_bounding_box()
    for actual, expected in zip((bounds.min, bounds.max),
                                (group['ueBoxCm']['min'], group['ueBoxCm']['max'])):
        drift = max(abs(v - expected[i]) for i, v in enumerate((actual.x, actual.y, actual.z)))
        require(drift < 1.0, f'{group["id"]}: world-baked bounds drift {drift} cm')
    slots = list(mesh.static_materials)
    require(len(slots) == len(group['materials']), f'{group["id"]}: wrong material slot count')
    require(all(slot.material_interface for slot in slots), f'{group["id"]}: empty material slot')
    for slot, expected in zip(slots, group['materials']):
        require(slot.material_interface.get_name().startswith(expected['name']),
                f'{group["id"]}: material slot {slot.material_interface.get_name()} != {expected["name"]}')


def load_meshes():
    result = {}
    for group in SPEC['groups']:
        mesh = ue.load_asset(mesh_path(group))
        require(isinstance(mesh, ue.StaticMesh), 'Missing StaticMesh: ' + mesh_path(group))
        verify_mesh(mesh, group)
        result[group['id']] = mesh
    return result


def find_unique_tagged(all_actors, tag):
    matches = [actor for actor in all_actors if tag in tags_of(actor)]
    require(len(matches) <= 1, f'Duplicate actor tag {tag}: {len(matches)} actors')
    return matches[0] if matches else None


def set_tags(actor, group):
    kept = [tag for tag in tags_of(actor) if not tag.startswith('AW_Prop_')]
    actor.tags = [ue.Name(tag) for tag in kept + [group['tag']]]


def set_default_visibility(actor, group):
    # Editor assets remain inspectable; only gameplay visibility follows the source
    # snapshot until the Pawn replaces it each frame.
    try:
        actor.set_actor_hidden_in_game(not group['defaultVisible'])
    except Exception:
        # Older editor builds may omit this BlueprintCallable wrapper. The tags and
        # manifest still carry the rule, so Pawn integration is unaffected.
        pass


def place_actor(actor, group, mesh):
    tag = group['tag']
    actor.set_actor_label(tag)
    actor.set_actor_location(ue.Vector(0, 0, 0), False, False)
    actor.set_actor_rotation(ue.Rotator(0, 0, 0), False)
    component = actor.static_mesh_component
    require(component is not None, f'{tag}: missing StaticMeshComponent')
    component.set_mobility(ue.ComponentMobility.MOVABLE)
    component.set_static_mesh(mesh)
    component.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    component.set_cast_shadow(True)
    set_tags(actor, group)
    set_default_visibility(actor, group)


def verify_actor(actor, group, mesh):
    tag = group['tag']
    require(isinstance(actor, ue.StaticMeshActor), f'{tag}: wrong actor class')
    require(actor.get_actor_label() == tag, f'{tag}: wrong editor label')
    require(tag in tags_of(actor), f'{tag}: missing runtime actor tag')
    component = actor.static_mesh_component
    require(component is not None, f'{tag}: missing StaticMeshComponent')
    require(component.mobility == ue.ComponentMobility.MOVABLE, f'{tag}: component is not Movable')
    require(component.static_mesh == mesh, f'{tag}: wrong StaticMesh')
    location = actor.get_actor_location()
    require(max(abs(location.x), abs(location.y), abs(location.z)) < 0.1,
            f'{tag}: world-baked actor must stay at origin')
    rotation = actor.get_actor_rotation()
    require(max(abs(rotation.roll), abs(rotation.pitch), abs(rotation.yaw)) < 0.01,
            f'{tag}: world-baked actor must keep identity rotation')
    ue.log(f'THREE_DAY_PROP {tag}: {group["triangles"]} tris, {group["sourceMeshCount"]} source meshes')


require(SPEC.get('version') == 1, 'Unsupported day-props.json version')
require(SPEC.get('targetMap') == MAP, 'day-props.json targets a different map: ' + str(SPEC.get('targetMap')))
require(all(group.get('tag', '').startswith('AW_Prop_') for group in SPEC.get('groups', [])),
        'Every day prop must carry an AW_Prop_* actor tag')
require(not any('AW_Door_' in group.get('tag', '') or 'Door' in group.get('id', '') for group in SPEC['groups']),
        'Door leaves must remain owned by import_three_doors.py')
require(len({group['id'] for group in SPEC['groups']}) == len(SPEC['groups']), 'Duplicate group id in manifest')
require(len({group['tag'] for group in SPEC['groups']}) == len(SPEC['groups']), 'Duplicate group tag in manifest')
require(asset.does_asset_exist(MAP), f'Existing map required: {MAP}')
require((SOURCE / SPEC['glb']).is_file(), 'Missing ' + str(SOURCE / SPEC['glb']))

if not VERIFY_ONLY and (REIMPORT or missing_meshes()):
    import_glb()
meshes = load_meshes()

require(level.load_level(MAP), f'Cannot load existing map {MAP}')
world = unreal_editor.get_editor_world()
require(world.get_path_name().split('.')[0] == MAP, f'Unexpected editor world: {world.get_path_name()}')

all_actors = list(actors.get_all_level_actors())
for group in SPEC['groups']:
    actor = find_unique_tagged(all_actors, group['tag'])
    if actor is None:
        require(not VERIFY_ONLY, f'Missing tagged actor {group["tag"]}')
        actor = actors.spawn_actor_from_class(ue.StaticMeshActor, ue.Vector(0, 0, 0), ue.Rotator(0, 0, 0))
        require(actor is not None, f'Cannot spawn {group["tag"]}')
        all_actors.append(actor)
    if not VERIFY_ONLY:
        place_actor(actor, group, meshes[group['id']])
    verify_actor(actor, group, meshes[group['id']])

managed = [actor for actor in actors.get_all_level_actors()
           if any(tag.startswith('AW_Prop_') for tag in tags_of(actor))]
require(len(managed) >= len(SPEC['groups']), 'Some managed day-prop actors are missing')

if not VERIFY_ONLY:
    require(level.save_current_level(), f'Cannot save existing map {MAP}')
ue.log('THREE_DAY_PROPS_OK ' + MAP + (' (readback)' if VERIFY_ONLY else ' (saved)'))
