#!/usr/bin/env python3
"""Author the standalone courtyard morning-bell meshes and review renders.

The model is intentionally authored around the existing UE pivot at
(136, -104, 300) cm.  Blender metres map 1:1 to UE centimetres after glTF
import; the actor root is the hinge centre, +Y points toward the wall/eave.

Run:
  /Applications/Blender.app/Contents/MacOS/Blender -b --python Tools/morning_bell/build_model.py

Files written:
  Tools/morning_bell/generated/AshMorningBell.glb
  Tools/morning_bell/generated/manifest.json
  Tools/morning_bell/review/*.png
"""
from __future__ import annotations

import json
import math
import os
import random
from pathlib import Path

import bpy
from mathutils import Quaternion, Vector

ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = ROOT / 'Tools' / 'morning_bell' / 'generated'
REVIEW_DIR = ROOT / 'Tools' / 'morning_bell' / 'review'
OUT_DIR.mkdir(parents=True, exist_ok=True)
REVIEW_DIR.mkdir(parents=True, exist_ok=True)

GLB = OUT_DIR / 'AshMorningBell.glb'
MANIFEST = OUT_DIR / 'manifest.json'

MATERIAL_ORDER = ['AshMorningBell_Bronze', 'AshMorningBell_Inner', 'AshMorningBell_Iron', 'AshMorningBell_Timber', 'AshMorningBell_Rope']
MATERIALS = {}

TAU = math.tau


def clear_scene() -> None:
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete(use_global=False)
    for block in (bpy.data.meshes, bpy.data.curves, bpy.data.materials, bpy.data.cameras, bpy.data.lights):
        if block is not bpy.data.materials:
            for item in list(block):
                if item.users == 0:
                    block.remove(item)


def make_preview_material(name: str, color, metallic: float, roughness: float, noise_scale=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = (*color, 1.0)
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new('ShaderNodeOutputMaterial')
    out.location = (420, 0)
    bsdf = nodes.new('ShaderNodeBsdfPrincipled')
    bsdf.location = (80, 0)
    bsdf.inputs['Base Color'].default_value = (*color, 1.0)
    bsdf.inputs['Metallic'].default_value = metallic
    bsdf.inputs['Roughness'].default_value = roughness
    links.new(bsdf.outputs['BSDF'], out.inputs['Surface'])
    if noise_scale > 0:
        coord = nodes.new('ShaderNodeTexCoord')
        coord.location = (-700, 80)
        noise = nodes.new('ShaderNodeTexNoise')
        noise.location = (-480, 80)
        noise.inputs['Scale'].default_value = noise_scale
        noise.inputs['Detail'].default_value = 5.0
        noise.inputs['Roughness'].default_value = 0.68
        ramp = nodes.new('ShaderNodeValToRGB')
        ramp.location = (-230, 150)
        ramp.color_ramp.elements[0].position = 0.30
        ramp.color_ramp.elements[1].position = 0.78
        dark = tuple(max(0.0, c * 0.48) for c in color)
        light = tuple(min(1.0, c * 1.20 + 0.015) for c in color)
        ramp.color_ramp.elements[0].color = (*dark, 1.0)
        ramp.color_ramp.elements[1].color = (*light, 1.0)
        links.new(coord.outputs['Generated'], noise.inputs['Vector'])
        links.new(noise.outputs['Fac'], ramp.inputs['Fac'])
        links.new(ramp.outputs['Color'], bsdf.inputs['Base Color'])
        rough = nodes.new('ShaderNodeMapRange')
        rough.location = (-230, -120)
        rough.inputs['From Min'].default_value = 0.2
        rough.inputs['From Max'].default_value = 0.8
        rough.inputs['To Min'].default_value = max(0.06, roughness - 0.14)
        rough.inputs['To Max'].default_value = min(1.0, roughness + 0.14)
        links.new(noise.outputs['Fac'], rough.inputs['Value'])
        links.new(rough.outputs['Result'], bsdf.inputs['Roughness'])
    return mat


def setup_materials() -> None:
    MATERIALS['AshMorningBell_Bronze'] = make_preview_material('AshMorningBell_Bronze', (0.205, 0.105, 0.035), 0.90, 0.38, 8.0)
    MATERIALS['AshMorningBell_Inner'] = make_preview_material('AshMorningBell_Inner', (0.020, 0.015, 0.011), 0.50, 0.86, 5.0)
    MATERIALS['AshMorningBell_Iron'] = make_preview_material('AshMorningBell_Iron', (0.027, 0.024, 0.021), 0.78, 0.70, 12.0)
    MATERIALS['AshMorningBell_Timber'] = make_preview_material('AshMorningBell_Timber', (0.070, 0.043, 0.022), 0.0, 0.86, 18.0)
    MATERIALS['AshMorningBell_Rope'] = make_preview_material('AshMorningBell_Rope', (0.120, 0.078, 0.041), 0.0, 0.95, 26.0)


class MeshBuilder:
    def __init__(self, name: str):
        self.name = name
        self.verts: list[tuple[float, float, float]] = []
        self.faces: list[tuple[int, ...]] = []
        self.face_mats: list[int] = []
        self.face_smooth: list[bool] = []

    def add_face(self, verts, material: str, smooth=True):
        start = len(self.verts)
        self.verts.extend((float(v[0]), float(v[1]), float(v[2])) for v in verts)
        self.faces.append(tuple(range(start, start + len(verts))))
        self.face_mats.append(MATERIAL_ORDER.index(material))
        self.face_smooth.append(smooth)

    def add_mesh(self, vertices, faces, material: str, smooth=False, transform=None):
        start = len(self.verts)
        for v in vertices:
            p = Vector(v)
            if transform is not None:
                p = transform @ p
            self.verts.append((p.x, p.y, p.z))
        for face in faces:
            self.faces.append(tuple(start + int(i) for i in face))
            self.face_mats.append(MATERIAL_ORDER.index(material))
            self.face_smooth.append(smooth)

    def add_object(self, obj, material: str):
        deps = bpy.context.evaluated_depsgraph_get()
        evaluated = obj.evaluated_get(deps)
        mesh = evaluated.to_mesh()
        self.add_mesh(
            [tuple(v.co) for v in mesh.vertices],
            [tuple(p.vertices) for p in mesh.polygons],
            material,
            smooth=any(p.use_smooth for p in mesh.polygons),
            transform=obj.matrix_world.copy(),
        )
        evaluated.to_mesh_clear()

    def add_lathe(self, profile, segments=48, material_by_strip=None, ripple=0.0):
        rings = []
        for idx, (radius, z) in enumerate(profile):
            if abs(radius) < 1e-7:
                rings.append([len(self.verts)])
                self.verts.append((0.0, 0.0, float(z)))
                continue
            ring = []
            for seg in range(segments):
                a = TAU * seg / segments
                wobble = 1.0
                if ripple > 0.0:
                    wobble += ripple * (0.55 * math.sin(a * 7.0 + z * 31.0) + 0.45 * math.sin(a * 13.0 - z * 47.0))
                r = float(radius) * wobble
                ring.append(len(self.verts))
                self.verts.append((r * math.cos(a), r * math.sin(a), float(z)))
            rings.append(ring)
        for i in range(len(profile) - 1):
            a_ring, b_ring = rings[i], rings[i + 1]
            material = material_by_strip[i] if material_by_strip else 'AshMorningBell_Bronze'
            if len(a_ring) == 1 and len(b_ring) == 1:
                continue
            if len(a_ring) == 1:
                pole = a_ring[0]
                for seg in range(segments):
                    nxt = (seg + 1) % segments
                    self.faces.append((pole, b_ring[seg], b_ring[nxt]))
                    self.face_mats.append(MATERIAL_ORDER.index(material))
                    self.face_smooth.append(True)
            elif len(b_ring) == 1:
                pole = b_ring[0]
                for seg in range(segments):
                    nxt = (seg + 1) % segments
                    self.faces.append((a_ring[seg], a_ring[nxt], pole))
                    self.face_mats.append(MATERIAL_ORDER.index(material))
                    self.face_smooth.append(True)
            else:
                for seg in range(segments):
                    nxt = (seg + 1) % segments
                    self.faces.append((a_ring[seg], a_ring[nxt], b_ring[nxt], b_ring[seg]))
                    self.face_mats.append(MATERIAL_ORDER.index(material))
                    self.face_smooth.append(True)

    def finish(self):
        mesh = bpy.data.meshes.new(self.name + '_Mesh')
        mesh.from_pydata(self.verts, [], self.faces)
        mesh.update(calc_edges=True)
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.collection.objects.link(obj)
        used = sorted(set(self.face_mats))
        slot_for_material = {mat: slot for slot, mat in enumerate(used)}
        for mat in used:
            mesh.materials.append(MATERIALS[MATERIAL_ORDER[mat]])
        for polygon, mat, smooth in zip(mesh.polygons, self.face_mats, self.face_smooth):
            polygon.material_index = slot_for_material[mat]
            polygon.use_smooth = smooth
        # Correct any winding mistakes introduced by the hand-built profiles.
        bm = __import__('bmesh').new()
        bm.from_mesh(mesh)
        __import__('bmesh').ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        mesh.update()
        # A real UV0 keeps MikkTSpace from seeing degenerate tangent bases.
        # The UE materials use procedural world-space detail, but the UVs make
        # the imported assets safe for future normal maps and decals too.
        bpy.ops.object.select_all(action='DESELECT')
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        try:
            bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.018)
        except Exception:
            bpy.ops.uv.cube_project(cube_size=1.0)
        bpy.ops.object.mode_set(mode='OBJECT')
        return obj


def temp_box(center, size, bevel=0.0):
    bpy.ops.mesh.primitive_cube_add(location=center)
    obj = bpy.context.object
    obj.scale = (size[0] * 0.5, size[1] * 0.5, size[2] * 0.5)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel > 0:
        mod = obj.modifiers.new('soft forged edges', 'BEVEL')
        mod.width = bevel
        mod.segments = 2
        mod.limit_method = 'ANGLE'
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return obj


def temp_cylinder(center, radius, depth, rotation=(0, 0, 0), vertices=24, smooth=True):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth, end_fill_type='NGON', location=center, rotation=rotation)
    obj = bpy.context.object
    if smooth:
        bpy.ops.object.shade_smooth()
    return obj


def temp_torus(center, major, minor, axis='Z', major_segments=40, minor_segments=10):
    rotation = (0, 0, 0)
    if axis == 'X':
        rotation = (0, math.pi / 2, 0)
    elif axis == 'Y':
        rotation = (math.pi / 2, 0, 0)
    bpy.ops.mesh.primitive_torus_add(
        major_radius=major,
        minor_radius=minor,
        major_segments=major_segments,
        minor_segments=minor_segments,
        location=center,
        rotation=rotation,
    )
    obj = bpy.context.object
    bpy.ops.object.shade_smooth()
    return obj


def temp_beam_between(p0, p1, width, depth):
    p0, p1 = Vector(p0), Vector(p1)
    delta = p1 - p0
    length = delta.length
    if length < 1e-8:
        raise ValueError('zero length beam')
    bpy.ops.mesh.primitive_cube_add(location=(p0 + p1) * 0.5)
    obj = bpy.context.object
    obj.scale = (width * 0.5, depth * 0.5, length * 0.5)
    obj.rotation_mode = 'QUATERNION'
    obj.rotation_quaternion = Vector((0, 0, 1)).rotation_difference(delta.normalized())
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    mod = obj.modifiers.new('soft forged edges', 'BEVEL')
    mod.width = min(width, depth) * 0.10
    mod.segments = 2
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    return obj


def temp_ico(center, radius, scale=(1, 1, 1), subdivisions=2):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdivisions, radius=radius, location=center)
    obj = bpy.context.object
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bpy.ops.object.shade_smooth()
    return obj


def build_bell() -> bpy.types.Object:
    b = MeshBuilder('SM_AshMorningBell_Bell')
    outer = [
        (0.000, -0.305),
        (0.070, -0.315),
        (0.094, -0.340),
        (0.108, -0.390),
        (0.126, -0.460),
        (0.148, -0.530),
        (0.178, -0.610),
        (0.214, -0.690),
        (0.248, -0.770),
        (0.276, -0.825),
        (0.285, -0.854),
        (0.270, -0.874),
        (0.238, -0.812),
        (0.190, -0.700),
        (0.150, -0.590),
        (0.116, -0.470),
        (0.090, -0.390),
        (0.000, -0.350),
    ]
    strip_materials = ['AshMorningBell_Bronze'] * 11 + ['AshMorningBell_Inner'] * 6
    b.add_lathe(outer, segments=64, material_by_strip=strip_materials, ripple=0.008)

    # Crown saddle and the swinging hanger loop.  The loop is centred on the
    # hinge axis at z=0 and remains captured by the fixed axle.
    crown_profile = [
        (0.000, -0.340), (0.075, -0.330), (0.094, -0.300),
        (0.072, -0.274), (0.045, -0.254), (0.000, -0.248),
    ]
    b.add_lathe(crown_profile, segments=40, material_by_strip=['AshMorningBell_Bronze'] * 5)
    connector = temp_cylinder((0, 0, -0.145), 0.035, 0.225, vertices=18)
    b.add_object(connector, 'AshMorningBell_Iron')
    bpy.data.objects.remove(connector, do_unlink=True)
    loop = temp_torus((0, 0, 0.0), 0.087, 0.023, axis='X', major_segments=36, minor_segments=10)
    b.add_object(loop, 'AshMorningBell_Iron')
    bpy.data.objects.remove(loop, do_unlink=True)

    # Raised cast bands and eight low bosses break up the broad bronze surface
    # without turning it into noisy decoration.
    for z, major, minor in ((-0.395, 0.110, 0.0080), (-0.585, 0.168, 0.0095), (-0.735, 0.229, 0.0090), (-0.846, 0.278, 0.0080)):
        t = temp_torus((0, 0, z), major, minor, axis='Z', major_segments=56, minor_segments=8)
        b.add_object(t, 'AshMorningBell_Bronze')
        bpy.data.objects.remove(t, do_unlink=True)
    for z, radius, count, phase in ((-0.510, 0.138, 6, 0.0), (-0.680, 0.210, 6, math.pi / 6)):
        for i in range(count):
            a = phase + TAU * i / count
            radial = Vector((math.cos(a), math.sin(a), 0))
            center = Vector((radial.x * radius, radial.y * radius, z))
            q = Vector((0, 0, 1)).rotation_difference(radial)
            boss = temp_cylinder(center, 0.022, 0.012, rotation=q.to_euler(), vertices=16)
            b.add_object(boss, 'AshMorningBell_Bronze')
            bpy.data.objects.remove(boss, do_unlink=True)
    # A small cast mark under the lip gives scale from the player's eye line.
    mark = temp_box((0, -0.274, -0.800), (0.060, 0.012, 0.034), bevel=0.005)
    b.add_object(mark, 'AshMorningBell_Bronze')
    bpy.data.objects.remove(mark, do_unlink=True)
    return b.finish()


def build_frame() -> bpy.types.Object:
    b = MeshBuilder('SM_AshMorningBell_Frame')
    pieces = []
    pieces.append((temp_box((0, 0.02, 0.055), (1.08, 0.155, 0.16), bevel=0.016), 'AshMorningBell_Timber'))
    pieces.append((temp_cylinder((0, 0.02, 0.02), 0.032, 1.16, rotation=(0, math.pi / 2, 0), vertices=20), 'AshMorningBell_Iron'))
    for x in (-0.50, 0.50):
        pieces.append((temp_box((x, 0.12, 0.055), (0.115, 0.32, 0.18), bevel=0.012), 'AshMorningBell_Timber'))
        pieces.append((temp_beam_between((x, 0.20, -0.02), (x, 0.55, -0.26), 0.075, 0.075), 'AshMorningBell_Timber'))
        pieces.append((temp_box((x, 0.565, 0.0), (0.17, 0.038, 0.54), bevel=0.008), 'AshMorningBell_Iron'))
        for dz in (-0.21, 0.21):
            bolt = temp_cylinder((x, 0.585, dz), 0.018, 0.025, rotation=(math.pi / 2, 0, 0), vertices=12)
            pieces.append((bolt, 'AshMorningBell_Iron'))
    for x in (-0.31, 0.31):
        pieces.append((temp_box((x, 0.02, 0.056), (0.048, 0.175, 0.185), bevel=0.005), 'AshMorningBell_Iron'))
    # Iron caps capture the axle at both ends.
    for x in (-0.46, 0.46):
        pieces.append((temp_cylinder((x, 0.02, 0.02), 0.052, 0.055, rotation=(0, math.pi / 2, 0), vertices=16), 'AshMorningBell_Iron'))
    # A narrow top weather strip reads as a single forged headstock from below.
    pieces.append((temp_box((0, 0.18, 0.155), (1.02, 0.10, 0.052), bevel=0.008), 'AshMorningBell_Iron'))
    for obj, mat in pieces:
        b.add_object(obj, mat)
        bpy.data.objects.remove(obj, do_unlink=True)
    return b.finish()


def build_clapper() -> bpy.types.Object:
    b = MeshBuilder('SM_AshMorningBell_Clapper')
    ring = temp_torus((0, 0, 0.0), 0.042, 0.011, axis='X', major_segments=28, minor_segments=8)
    b.add_object(ring, 'AshMorningBell_Iron')
    bpy.data.objects.remove(ring, do_unlink=True)
    stem = temp_cylinder((0, 0, -0.165), 0.020, 0.30, vertices=16)
    b.add_object(stem, 'AshMorningBell_Iron')
    bpy.data.objects.remove(stem, do_unlink=True)
    collar = temp_cylinder((0, 0, -0.325), 0.033, 0.035, vertices=18)
    b.add_object(collar, 'AshMorningBell_Iron')
    bpy.data.objects.remove(collar, do_unlink=True)
    bulb_profile = [
        (0.000, -0.325), (0.030, -0.345), (0.058, -0.385),
        (0.072, -0.425), (0.070, -0.468), (0.055, -0.500),
        (0.030, -0.524), (0.000, -0.535),
    ]
    b.add_lathe(bulb_profile, segments=28, material_by_strip=['AshMorningBell_Iron'] * 7, ripple=0.015)
    return b.finish()


def add_tube(builder: MeshBuilder, points, radius, sides, material):
    verts = [Vector(p) for p in points]
    if len(verts) < 2:
        return
    first_tangent = (verts[1] - verts[0]).normalized()
    side = Vector((1, 0, 0)) if abs(first_tangent.dot(Vector((1, 0, 0)))) < 0.9 else Vector((0, 1, 0))
    rings = []
    for i, p in enumerate(verts):
        tangent = (verts[min(i + 1, len(verts) - 1)] - verts[max(i - 1, 0)]).normalized()
        n = (side - tangent * side.dot(tangent)).normalized()
        bn = tangent.cross(n).normalized()
        ring = []
        for s in range(sides):
            a = TAU * s / sides
            q = p + (n * math.cos(a) + bn * math.sin(a)) * radius
            ring.append(len(builder.verts))
            builder.verts.append((q.x, q.y, q.z))
        rings.append(ring)
    for i in range(len(rings) - 1):
        for s in range(sides):
            nxt = (s + 1) % sides
            builder.faces.append((rings[i][s], rings[i][nxt], rings[i + 1][nxt], rings[i + 1][s]))
            builder.face_mats.append(MATERIAL_ORDER.index(material))
            builder.face_smooth.append(True)
    for ring, reverse in ((rings[0], True), (rings[-1], False)):
        center_idx = len(builder.verts)
        center = sum((Vector(builder.verts[i]) for i in ring), Vector()) / sides
        builder.verts.append((center.x, center.y, center.z))
        for s in range(sides):
            nxt = (s + 1) % sides
            if reverse:
                builder.faces.append((center_idx, ring[nxt], ring[s]))
            else:
                builder.faces.append((center_idx, ring[s], ring[nxt]))
            builder.face_mats.append(MATERIAL_ORDER.index(material))
            builder.face_smooth.append(True)


def build_rope() -> bpy.types.Object:
    b = MeshBuilder('SM_AshMorningBell_Rope')
    # The local origin is the bell mouth.  The braid reaches up into the bell
    # and ends at z=-1.40 in actor space, preserving the 1.60 m pull height.
    for strand in range(3):
        points = []
        n = 58
        for i in range(n):
            t = i / (n - 1)
            z = 0.48 - 1.04 * t
            phase = TAU * (t * 13.5 + strand / 3.0)
            radial = 0.0105 * (1.0 - 0.22 * t)
            points.append((radial * math.cos(phase), radial * math.sin(phase), z))
        add_tube(b, points, 0.0062, 7, 'AshMorningBell_Rope')
    # Dense knot and pull loop at the bottom, still within the 1.60 m reach.
    knot = temp_torus((0, 0, -0.505), 0.038, 0.017, axis='Y', major_segments=22, minor_segments=8)
    b.add_object(knot, 'AshMorningBell_Rope')
    bpy.data.objects.remove(knot, do_unlink=True)
    loop = temp_torus((0, 0, -0.555), 0.052, 0.014, axis='X', major_segments=24, minor_segments=8)
    b.add_object(loop, 'AshMorningBell_Rope')
    bpy.data.objects.remove(loop, do_unlink=True)
    # Three short loose fibres keep the base from reading as a perfect bead.
    for i, a in enumerate((0.3, 2.4, 4.3)):
        p0 = (0.013 * math.cos(a), 0.013 * math.sin(a), -0.470)
        p1 = (0.028 * math.cos(a), 0.028 * math.sin(a), -0.535 - 0.025 * i)
        add_tube(b, (p0, p1), 0.0022, 5, 'AshMorningBell_Rope')
    return b.finish()


def bounds_cm(obj):
    # Unreal's glTF importer maps Blender XYZ to UE (X, -Y, Z).
    corners = []
    for corner in obj.bound_box:
        c = obj.matrix_world @ Vector(corner)
        corners.append(Vector((c.x, -c.y, c.z)))
    mn = [min(c[i] for c in corners) * 100.0 for i in range(3)]
    mx = [max(c[i] for c in corners) * 100.0 for i in range(3)]
    return mn, mx


def triangle_count(obj):
    return sum(max(0, len(p.vertices) - 2) for p in obj.data.polygons)


def export_assets(objects):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.export_scene.gltf(
        filepath=str(GLB),
        export_format='GLB',
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_materials='EXPORT',
        export_cameras=False,
        export_lights=False,
        export_extras=True,
    )
    manifest = {
        'version': 1,
        'glb': GLB.name,
        'coordinateSpace': 'Blender metres; Unreal glTF import maps Blender (X,Y,Z) to UE (X,-Y,Z) centimetres.',
        'actorPivot': {'ueCm': [136.0, -104.0, 300.0], 'blenderM': [1.36, -1.04, 3.0]},
        'pullHeightCm': 160.0,
        'componentOffsetsM': {
            'SM_AshMorningBell_Frame': [0.0, 0.0, 0.0],
            'SM_AshMorningBell_Bell': [0.0, 0.0, 0.0],
            'SM_AshMorningBell_Clapper': [0.0, 0.0, -0.34],
            'SM_AshMorningBell_Rope': [0.0, 0.0, -0.82],
        },
        'assets': [],
        'materials': MATERIAL_ORDER,
    }
    for obj in objects:
        mn, mx = bounds_cm(obj)
        manifest['assets'].append({
            'name': obj.name,
            'triangles': triangle_count(obj),
            'blenderBoundsM': {
                'min': [round(v / 100.0, 6) for v in mn],
                'max': [round(v / 100.0, 6) for v in mx],
            },
            'ueBoxCm': {'min': mn, 'max': mx},
            'materialSlots': [m.name for m in obj.data.materials],
            'actorBoundsM': {
                'min': [round(v / 100.0 + manifest['componentOffsetsM'][obj.name][i], 6) for i, v in enumerate(mn)],
                'max': [round(v / 100.0 + manifest['componentOffsetsM'][obj.name][i], 6) for i, v in enumerate(mx)],
            },
        })
    MANIFEST.write_text(json.dumps(manifest, indent=2) + '\n')
    return manifest


def look_at(obj, target):
    direction = Vector(target) - obj.location
    obj.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()


def make_stage():
    # Small preview stage, deliberately excluded from the GLB selection.
    def stage_material(name, color, roughness):
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        mat.diffuse_color = (*color, 1.0)
        nodes = mat.node_tree.nodes
        links = mat.node_tree.links
        nodes.clear()
        out = nodes.new('ShaderNodeOutputMaterial')
        bsdf = nodes.new('ShaderNodeBsdfPrincipled')
        bsdf.inputs['Base Color'].default_value = (*color, 1.0)
        bsdf.inputs['Roughness'].default_value = roughness
        links.new(bsdf.outputs['BSDF'], out.inputs['Surface'])
        return mat
    floor_mat = stage_material('ReviewFloor', (0.055, 0.060, 0.062), 0.91)
    wall_mat = stage_material('ReviewWall', (0.070, 0.072, 0.069), 0.96)
    bpy.ops.mesh.primitive_plane_add(size=7, location=(0, 0, -1.50))
    floor = bpy.context.object
    floor.data.materials.append(floor_mat)
    bpy.ops.mesh.primitive_plane_add(size=7, location=(0, 0.605, 0.0), rotation=(math.pi / 2, 0, 0))
    wall = bpy.context.object
    wall.data.materials.append(wall_mat)

    world = bpy.context.scene.world
    world.use_nodes = True
    bg = world.node_tree.nodes.get('Background')
    bg.inputs['Color'].default_value = (0.014, 0.017, 0.019, 1)
    bg.inputs['Strength'].default_value = 0.28

    def area(name, loc, energy, size, color):
        data = bpy.data.lights.new(name, 'AREA')
        data.energy = energy
        data.shape = 'DISK'
        data.size = size
        data.color = color
        obj = bpy.data.objects.new(name, data)
        bpy.context.collection.objects.link(obj)
        obj.location = loc
        look_at(obj, (0, 0, -0.55))
    area('Key', (2.1, -2.0, 1.9), 760, 2.3, (1.0, 0.68, 0.40))
    area('Fill', (-2.2, -1.1, 0.5), 460, 2.0, (0.38, 0.54, 0.78))
    area('Rim', (1.2, 1.4, 1.7), 690, 1.3, (1.0, 0.48, 0.22))

    cam_data = bpy.data.cameras.new('ReviewCamera')
    cam = bpy.data.objects.new('ReviewCamera', cam_data)
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    return cam


def render_previews(cam):
    scene = bpy.context.scene
    try:
        scene.render.engine = 'BLENDER_EEVEE_NEXT'
    except Exception:
        scene.render.engine = 'BLENDER_EEVEE'
    try:
        scene.eevee.taa_render_samples = 64
    except Exception:
        pass
    scene.render.resolution_x = 700
    scene.render.resolution_y = 900
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.render.film_transparent = False
    scene.view_settings.look = 'AgX - Medium High Contrast'
    views = (
        ('hero', (1.38, -2.55, 1.02), (0, 0.05, -0.55), 58),
        ('side', (2.65, -0.40, 0.48), (0, 0.04, -0.56), 62),
        ('detail', (0.72, -1.16, 0.04), (0, 0.01, -0.56), 74),
        ('underside', (0.72, -1.34, -1.20), (0, 0.00, -0.58), 62),
    )
    for name, loc, target, lens in views:
        cam.location = loc
        cam.data.lens = lens
        look_at(cam, target)
        scene.render.filepath = str(REVIEW_DIR / f'AshMorningBell_{name}.png')
        bpy.ops.render.render(write_still=True)
        print('ASH_MORNING_BELL_REVIEW', name, scene.render.filepath)


def main():
    random.seed(7)
    clear_scene()
    setup_materials()
    objects = [build_frame(), build_bell(), build_clapper(), build_rope()]
    manifest = export_assets(objects)
    # The exported meshes keep their own local pivots.  Move the articulated
    # pieces into actor space only for the preview stage, after the GLB is saved.
    by_name = {obj.name: obj for obj in objects}
    by_name['SM_AshMorningBell_Clapper'].location.z = -0.34
    by_name['SM_AshMorningBell_Rope'].location.z = -0.82
    cam = make_stage()
    render_previews(cam)
    print(f"ASH_MORNING_BELL_EXPORT_OK {GLB}")
    print('ASH_MORNING_BELL_ASSETS ' + ', '.join(a['name'] for a in manifest['assets']))


if __name__ == '__main__':
    main()
