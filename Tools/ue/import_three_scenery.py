"""Place the full original scenery, or read it back with AW_SCENERY_VERIFY=1."""
import json
import math
import os
from pathlib import Path
import sys
import struct
import unreal as ue

sys.path.insert(0, str(Path(__file__).resolve().parent))
from three_ism import component, fill, verify, require

level = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
asset = ue.EditorAssetLibrary
MAP = '/Game/Maps/ThreeOriginal'
ROOT = '/Game/ThreeOriginal/SceneryLayer'
SRC = Path(ue.Paths.project_dir()).resolve() / 'SourceArt/three/scenery'
PREFIX = 'Three_Distant_'
CHECK = os.environ.get('AW_SCENERY_VERIFY') == '1'
data = json.loads((SRC / 'scenery.json').read_text())


def import_file(file):
    task = ue.AssetImportTask()
    task.filename = str(SRC / file)
    task.destination_path, task.automated, task.save = ROOT, True, True
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    require(task.imported_object_paths, 'No assets imported from ' + file)


def read_assets():
    base = ROOT + '/Scenery/StaticMeshes'
    if not CHECK and not asset.does_directory_exist(base):
        import_file('Scenery.glb')
    paths = asset.list_assets(base)
    require(len(paths) == len(data['prototypes']), 'Incomplete prototype set; check Interchange import')
    meshes = {}
    for p in data['prototypes']:
        key = p['key']; m = ue.load_asset(f'{base}/SM_{key}')
        require(isinstance(m, ue.StaticMesh), 'Missing mesh: ' + key)
        settings = m.get_editor_property('nanite_settings').copy()
        if not CHECK and settings.enabled:
            settings.enabled = False
            m.set_editor_property('nanite_settings', settings)
            require(asset.save_loaded_asset(m, False), 'Cannot persist mesh ' + key)
        require(not m.get_editor_property('nanite_settings').enabled, 'Unexpected Nanite fallback: ' + key)
        count = m.get_num_triangles(0)
        require(count == p['triangles'], f'{key}: LOD0 {count} differs from source {p["triangles"]}')
        box = m.get_bounding_box()
        for actual, src in zip((box.min, box.max), p['box']):
            require(max(abs(100 * src[j] - v) for v, j in zip((actual.x, actual.y, actual.z), (0,2,1))) < 1,
                    'Source bounds/pivot differ: ' + key)
        meshes[key] = m
    grain_path = ROOT + '/SceneryGrain'
    if not CHECK and not asset.does_asset_exist(grain_path):
        import_file('SceneryGrain.png')
    grain = ue.load_asset(grain_path)
    require(isinstance(grain, ue.Texture2D), 'Missing scenery noise')
    if not CHECK and (grain.srgb or grain.compression_settings != ue.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP):
        grain.set_editor_property('srgb', False)
        grain.set_editor_property('compression_settings', ue.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        require(asset.save_loaded_asset(grain, False), 'Cannot persist linear noise texture')
    require(not grain.srgb and grain.compression_settings == ue.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP,
            'Grain must be linear and uncompressed')
    return meshes, grain


def verify_terrain_channels(meshes):
    # Compare rendered LOD0 buffers (not merely import settings) with GLB float channels.
    # UE can reorder triangles; source terrain is a heightfield with unique grid points.
    raw = (SRC / 'Scenery.glb').read_bytes()
    length, = struct.unpack_from('<I', raw, 12)
    gltf = json.loads(raw[20:20+length]); binary = memoryview(raw)[28+length:]
    def attribute(index, dims):
        a = gltf['accessors'][index]; view = gltf['bufferViews'][a['bufferView']]
        require(a['componentType'] == 5126 and a['type'] == 'VEC'+str(dims), 'Unexpected GLB encoding')
        start = view.get('byteOffset', 0) + a.get('byteOffset', 0)
        stride = view.get('byteStride', 4*dims)
        return [struct.unpack_from('<'+'f'*dims, binary, start+i*stride) for i in range(a['count'])]
    q = ue.GeometryScript_MeshQueries
    tested = 0
    for node in gltf['nodes']:
        key = node['name'].removeprefix('SM_')
        if not key.startswith('Land_'): continue
        attrs = gltf['meshes'][node['mesh']]['primitives'][0]['attributes']
        grid = {(round(x,4),round(z,4)): (rgb, uv) for (x,_,z),rgb,uv in zip(
            attribute(attrs['POSITION'],3), attribute(attrs['COLOR_0'],3), attribute(attrs['TEXCOORD_0'],2))}
        mesh = meshes[key]; count = mesh.get_num_triangles(0)
        dm, ok = ue.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(mesh, ue.DynamicMesh(),
            ue.GeometryScriptCopyMeshFromAssetOptions(), ue.GeometryScriptMeshReadLOD(lod_type=ue.GeometryScriptLODType.RENDER_DATA))
        require(ok == ue.GeometryScriptOutcomePins.SUCCESS, 'Cannot inspect LOD0 ' + key)
        for tri in range(0,count,max(1,count//8)):
            valid, *pos = q.get_triangle_positions(dm,tri)
            _, *colors, has_colors = q.get_triangle_vertex_colors(dm,tri)
            *uvs, has_uv = q.get_triangle_u_vs(dm,0,tri)
            require(valid and has_colors and has_uv, 'Missing terrain channels: ' + key)
            for p,c,t in zip(pos,colors,uvs):
                rgb,uv = grid[round(p.x/100,4),round(p.y/100,4)]
                require(max(abs(a-b) for a,b in zip(rgb,(c.r,c.g,c.b))) <= 1/255, 'Vertex color drift: ' + key)
                require(max(abs(a-b) for a,b in zip(uv,(t.x,t.y))) < .001, 'Biome UV drift: ' + key)
                tested += 1
    ue.log(f'SCENERY_TERRAIN_CHECK {tested} LOD0 triangle corners: RGB and biome UV match source')


def camera(label, pos, look, seen):
    # The original scenery-shots camera helper takes sim coords, unlike the mesh matrices.
    def cv(p): return ue.Vector(100*p[0], -100*p[2], 100*p[1])
    p, at = cv(pos), cv(look)
    rot = ue.MathLibrary.find_look_at_rotation(p, at)
    fov = math.degrees(2 * math.atan(math.tan(math.radians(55/2)) * 16/9))
    matches = [a for a in seen if a.get_actor_label() == label]
    require(len(matches) <= 1, 'Duplicate camera ' + label)
    if not matches:
        require(not CHECK, 'Missing camera ' + label)
        a = actors.spawn_actor_from_class(ue.CameraActor, p, rot)
        a.set_actor_label(label)
    else:
        a, = matches
    # CameraRig.update resets fixedCam to 55° vertical; UE takes a horizontal FOV.
    if not CHECK and abs(a.camera_component.field_of_view-fov) >= .001:
        a.camera_component.modify(); a.camera_component.set_field_of_view(fov)
    require((a.get_actor_location() - p).length() < .01
            and (a.get_actor_forward_vector()-rot.get_forward_vector()).length() < 1e-5
            and abs(a.camera_component.field_of_view-fov) < .001, 'Unexpected camera framing ' + label)


def assemble(meshes, grain):
    from three_scenery_materials import get_material
    mats = {k: get_material(k, v, data['air'], grain, ROOT, CHECK) for k,v in data['materials'].items()}
    require(level.load_level(MAP), 'Cannot open ' + MAP)
    seen = actors.get_all_level_actors()
    labels = [a.get_actor_label() for a in seen]
    require('Three_ReferenceCamera' in labels and sum(l.startswith('Three_Scatter_') for l in labels) == 8,
            'The preceding courtyard checkpoint is missing')
    def matches(key): return [a for a in seen if a.get_actor_label() == PREFIX + key]
    by_key = {p['key']: p for p in data['prototypes']}
    for key in data['meshes']:
        actors_here = matches(key)
        if actors_here:
            a, = actors_here
        else:
            require(not CHECK, 'Missing scenery actor: ' + key)
            a = actors.spawn_actor_from_class(ue.StaticMeshActor, ue.Vector()); a.set_actor_label(PREFIX + key)
        c = a.static_mesh_component; mat = mats[by_key[key]['kind']]
        if not CHECK:
            c.modify(); c.set_static_mesh(meshes[key]); c.set_material(0, mat)
            c.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION); c.set_cast_shadow(False)
        require(c.static_mesh == meshes[key] and c.get_material(0) == mat, 'Wrong asset on ' + key)
        # Actors remain at identity: the exported non-instanced pieces are already world-baked.
        tr = c.get_world_transform()
        for v in (ue.Vector(), ue.Vector(100,0,0), ue.Vector(0,100,0), ue.Vector(0,0,100)):
            require((tr.transform_location(v)-v).length() < .01, 'Double transform on ' + key)
    for g in data['groups']:
        c = component(PREFIX+g['key'], matches(g['key']), CHECK)
        m, mat = meshes[g['kind']], mats[g['kind']]
        if not CHECK: fill(c, g, m, mat)
        verify(c, g, m, mat)
    require(sum(a.get_actor_label().startswith(PREFIX) for a in actors.get_all_level_actors()) == 43,
            'Unexpected scenery actors')
    camera('Three_SceneryPanorama', (-30,70,70), (60,45,-50), seen)
    camera('Three_SceneryKeep', (58,46,-18), (120,72,-70), seen)
    if not CHECK:
        require(level.save_current_level(), 'Could not save ThreeOriginal')
    ue.log('SCENERY_OK ' + ('readback' if CHECK else 'saved'))


require(data['version'] == 1 and len(data['meshes']) == 19 and len(data['groups']) == 24
        and sum(len(g['instances']) for g in data['groups']) == 3200, 'Incomplete a7de377 scenery snapshot')
meshes, grain = read_assets()
ue.log('SCENERY_ASSETS_OK: 21 prototypes')
if CHECK: verify_terrain_channels(meshes)
if os.environ.get('AW_SCENERY_ASSETS_ONLY') != '1':
    assemble(meshes, grain)
