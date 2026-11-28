"""Targeted UE editor commandlet script. Default is read-only; ASH_CHAPEL_RAIL_APPLY=1 saves.
Run under UnrealEditor-Cmd -run=pythonscript -NullRHI; see README.md.
"""

from collections import Counter
import hashlib
import os
import struct

import unreal as ue

MESH = '/Game/ThreePlayable/Scene/Nanite/SM_AW_Scene_Furniture_NonOpaque'
MATERIALS = '/Game/ThreeOriginal/furniture/furniture/Materials/'
COPY = '/Game/ThreePlayable/NaniteBindings'  # AshThreeSceneMaterials strips this prefix.
MASK = '/InterchangeAssets/gltf/MaterialInstances/MI_Default_Mask_DS'
SLOTS = (8, 11, 13, 15, 17, 19)
CENTERS = (2030, 2030, 2210, 2210, 2390, 2390)
SCALE_X = 178 / 195  # 180 cm pitch; leave 2 cm between adjacent timber silhouettes.
BASELINE = '00bd721a5929a98d1c8480fdf9d2080b'
REPAIRED = '12c009269c8c33bd7a9e72528d486aaf'
UV_DATA = '31464adf2f4689b9f76ce8cc428182b449da517f3eca5a345c5c21759373548d'
UNCHANGED = 'c4f65859e503390f54e68aac8e49e7dd'  # UE geometry fingerprint of groups 6–8.


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def package(obj):
    return obj.get_path_name().split('.')[0]


def element_id(element):
    return element.get_editor_property('id_value')


def topology(desc):
    # `get_triangle_vertices` includes uninitialized entries on UE 5.8 Python.
    # Resolve the three vertex instances instead.
    tid = ue.TriangleID()
    rows = []
    vertices = {}
    ownership = {}
    for i in range(desc.get_triangle_count()):
        tid.set_editor_property('id_value', i)
        require(desc.is_triangle_valid(tid), f'Noncompact triangle IDs at {i}')
        g = element_id(desc.get_triangle_polygon_group(tid))
        ids = []
        for inst in desc.get_triangle_vertex_instances(tid):
            vertex = desc.get_vertex_instance_vertex(inst)
            j = element_id(vertex)
            ids.append(j)
            if j not in vertices:
                vertices[j] = (vertex, desc.get_vertex_position(vertex))
            require(ownership.setdefault(j, g) == g or (g >= 6 and ownership[j] >= 6),
                    f'Shared vertex across rail slot boundary: {j}')
        require(len(ids) == 3, f'Invalid triangle: {i}')
        rows.append((i, g, ids))
    return rows, vertices, ownership


def fingerprint(rows, verts, include=lambda _: True):
    digest = hashlib.md5()
    for i, g, ids in rows:
        if include(g):
            digest.update(struct.pack('<ii', i, g))
            for j in ids:
                p = verts[j][1]
                digest.update(struct.pack('<fff', p.x, p.y, p.z))
    return digest.hexdigest()


def uv_fingerprint(desc, channels):
    digest = hashlib.sha256()
    vid = ue.VertexInstanceID()
    for i in range(desc.get_vertex_instance_count()):
        vid.set_editor_property('id_value', i)
        require(desc.is_vertex_instance_valid(vid), f'Noncompact vertex instances at {i}')
        for channel in range(channels):
            uv = desc.get_vertex_instance_uv(vid, channel)
            digest.update(struct.pack('<ff', uv.x, uv.y))
    return digest.hexdigest()


def bounds(rows, verts):
    extents = []
    for g, center in enumerate(CENTERS):
        xs = [verts[j][1].x for _, group, ids in rows if group == g for j in ids]
        lo, hi = min(xs), max(xs)
        require(abs((lo + hi) / 2 - center) < 0.01, f'Unexpected rail center: {g}')
        extents.append((lo, hi))
    return extents


def material_parameters(mat, reference):
    lib = ue.MaterialEditingLibrary
    for kind in ('texture', 'scalar', 'vector', 'static_switch'):
        names = getattr(lib, f'get_{kind}_parameter_names')(reference)
        get = getattr(lib, f'get_material_instance_{kind}_parameter_value')
        for name in names:
            require(get(mat, name) == get(reference, name),
                    f'{mat.get_name()}: changed {kind} parameter {name}')


def verify_material(mat, source, parent):
    require(mat.get_blend_mode() == ue.BlendMode.BLEND_MASKED, f'{mat.get_name()}: expected Masked')
    require(mat.get_editor_property('parent') == parent, 'Incorrect mask parent')
    overrides = mat.get_editor_property('base_property_overrides')
    require(overrides.get_editor_property('override_two_sided') and overrides.get_editor_property('two_sided'),
            'Expected two-sided material')
    require(overrides.get_editor_property('override_opacity_mask_clip_value')
            and overrides.get_editor_property('opacity_mask_clip_value') == 0.5,
            'Incorrect alpha cutoff')
    material_parameters(mat, source)


def repair_material(source, parent):
    assets = ue.EditorAssetLibrary
    target = COPY + package(source).removeprefix('/Game')
    mat = assets.load_asset(target) if assets.does_asset_exist(target) else assets.duplicate_asset(package(source), target)
    require(isinstance(mat, ue.MaterialInstanceConstant), f'Cannot create {target}')
    lib = ue.MaterialEditingLibrary
    lib.set_material_instance_parent(mat, parent)
    overrides = source.get_editor_property('base_property_overrides').copy()
    overrides.set_editor_property('override_blend_mode', True)
    overrides.set_editor_property('blend_mode', ue.BlendMode.BLEND_MASKED)
    overrides.set_editor_property('override_two_sided', True)
    overrides.set_editor_property('two_sided', True)
    overrides.set_editor_property('override_opacity_mask_clip_value', True)
    overrides.set_editor_property('opacity_mask_clip_value', 0.5)
    mat.set_editor_property('base_property_overrides', overrides)
    lib.update_material_instance(mat)
    verify_material(mat, source, parent)
    return mat


def main():
    assets = ue.EditorAssetLibrary
    mesh = ue.load_asset(MESH)
    parent = ue.load_asset(MASK)
    require(mesh.get_num_lods() == 1 and not mesh.get_editor_property('nanite_settings').enabled,
            'Expected one conventional LOD')
    before_triangles = mesh.get_num_triangles(0)
    require(before_triangles == 15603, 'Unexpected renderer triangle count')
    desc = mesh.get_static_mesh_description(0)
    rows, verts, owner = topology(desc)
    require(Counter(g for _, g, _ in rows) == dict(enumerate((2480,)*6 + (318, 317, 88))),
            'Unexpected section counts')
    unchanged = fingerprint(rows, verts, lambda g: g >= 6)
    require(unchanged == UNCHANGED, f'Unexpected non-pew geometry: {unchanged}')
    paths = [package(s.material_interface) for s in mesh.static_materials]
    source_paths = [MATERIALS + f'furniture_{slot}' for slot in (*SLOTS, 21, 23, 28)]
    target_paths = [COPY + p.removeprefix('/Game') for p in source_paths[:6]] + source_paths[6:]
    current = fingerprint(rows, verts)
    channels = mesh.get_num_tex_coords(0)
    require(uv_fingerprint(desc, channels) == UV_DATA, 'Unexpected authored UV data')
    require(paths in (source_paths, target_paths), f'Unrecognized material bindings: {paths}')
    source = [ue.load_asset(p) for p in source_paths[:6]]
    require(all(m.get_blend_mode() == ue.BlendMode.BLEND_TRANSLUCENT for m in source),
            'Unexpected source material')

    def clearances(extents):
        return [round(extents[i + 2][0] - extents[i][1], 4) for i in range(4)]

    if paths == target_paths:
        require(current == REPAIRED, f'Unexpected repaired geometry: {current}')
        require(clearances(bounds(rows, verts)) == [2.0] * 4, 'Repaired width check failed')
        for i, p in enumerate(paths[:6]):
            verify_material(ue.load_asset(p), source[i], parent)
        print(f'ASH_CHAPEL_RAIL_VERIFIED triangles={before_triangles} gaps_cm={clearances(bounds(rows, verts))} '
              f'unchanged={unchanged} geometry={current} uv={UV_DATA} masked_slots=6')
        return

    require(current == BASELINE, f'Unexpected baseline geometry: {current}')
    require(clearances(bounds(rows, verts)) == [-15.0] * 4, 'Baseline overlap check failed')
    if os.environ.get('ASH_CHAPEL_RAIL_APPLY') != '1':
        print(f'ASH_CHAPEL_RAIL_BASELINE triangles={before_triangles} gaps_cm={clearances(bounds(rows, verts))}')
        return

    mats = [repair_material(m, parent) for m in source]
    never_stream = mesh.get_editor_property('never_stream')
    mesh.modify()
    for j, (vertex, p) in verts.items():
        g = owner[j]
        if g < 6:
            x = CENTERS[g] + (p.x - CENTERS[g]) * SCALE_X
            desc.set_vertex_position(vertex, ue.Vector(x, p.y, p.z))
    mesh.build_from_static_mesh_descriptions([desc], False, False)
    if mesh.get_editor_property('never_stream') != never_stream:
        mesh.set_editor_property('never_stream', never_stream)
    for i, mat in enumerate(mats):
        mesh.set_material(i, mat)
    after_desc = mesh.get_static_mesh_description(0)
    after_rows, after_verts, _ = topology(after_desc)
    require(mesh.get_num_tex_coords(0) == channels and uv_fingerprint(after_desc, channels) == UV_DATA,
            'UV data changed')
    require(rows == after_rows and mesh.get_num_triangles(0) == before_triangles,
            'Triangle topology changed')
    require(fingerprint(after_rows, after_verts, lambda g: g >= 6) == unchanged,
            'Non-pew geometry changed')
    require(clearances(bounds(after_rows, after_verts)) == [2.0] * 4, 'Repair did not clear overlaps')
    require(fingerprint(after_rows, after_verts) == REPAIRED, 'Unexpected repaired geometry')
    require([package(s.material_interface) for s in mesh.static_materials] == target_paths,
            'Unexpected final slot binding')
    for mat in mats:
        require(assets.save_loaded_asset(mat, False), f'Cannot save {package(mat)}')
    require(assets.save_loaded_asset(mesh, False), f'Cannot save {MESH}')
    print(f'ASH_CHAPEL_RAIL_SAVED triangles={before_triangles} gaps_cm={clearances(bounds(after_rows, after_verts))} '
          f'unchanged={unchanged} geometry={REPAIRED} uv={UV_DATA} masked_slots=6')


main()
