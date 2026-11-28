"""Build the additive watchman/wraith meshes used by AshCharactersPresentationComponent.

Run with Blender:
  /Applications/Blender.app/Contents/MacOS/Blender -b --python Tools/ue/character_build_aux.py

The generated GLB is intentionally source art, not a UE map. It contains only:
  - the watchman hood/mantle/cloak silhouette added by the original Three renderer
  - the procedural four-legged ragged wraith, split into body/head/leg parts so UE can
    animate the limb pivots without needing a source skeleton or plugin module.
"""
from pathlib import Path
import math

import bpy
from mathutils import Vector

OUT = Path(__file__).resolve().parent / "character_generated" / "character_aux.glb"
OUT.parent.mkdir(parents=True, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)


def make_material(name, color):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    material.diffuse_color = (*color, 1.0)
    material.use_backface_culling = False
    bsdf = material.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.96
        bsdf.inputs["Metallic"].default_value = 0.0
    return material


CLOTH = make_material("WatchmanCloth", (0.16, 0.12, 0.09))
RAG = make_material("WraithRag", (0.055, 0.065, 0.075))


def mesh_object(name, verts, faces, material):
    mesh = bpy.data.meshes.new(name + "Mesh")
    mesh.from_pydata(verts, [], faces)
    mesh.materials.append(material)
    mesh.update()
    mesh.validate()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    return obj


def cloth_shell(
    name,
    z0,
    z1,
    r0x,
    r0y,
    r1x,
    r1y,
    gap,
    rings,
    segments,
    tatter,
    material,
):
    verts = []
    faces = []
    for ring in range(rings + 1):
        t = ring / rings
        z = z0 + (z1 - z0) * t
        for segment in range(segments + 1):
            angle = gap * 0.5 + (2.0 * math.pi - gap) * segment / segments
            fold = (
                1.0
                + 0.045 * math.sin(angle * 7.0 + t * 4.0)
                + 0.022 * math.sin(angle * 17.0 - t * 8.0)
            )
            rx = (r0x + (r1x - r0x) * t) * fold
            ry = (r0y + (r1y - r0y) * t) * fold
            ragged_z = z + (
                math.sin(angle * 11.0 + segment * 0.7) * tatter * t if ring == 0 else 0.0
            )
            verts.append((rx * math.cos(angle), ry * math.sin(angle), ragged_z))
    stride = segments + 1
    for ring in range(rings):
        for segment in range(segments):
            a = ring * stride + segment
            b = a + 1
            c = a + stride
            d = c + 1
            faces.append((a, c, b))
            faces.append((b, c, d))
    return mesh_object(name, verts, faces, material)


# Front is +X. The source watchman body is rotated to +X at runtime.
cloth_shell(
    "SM_AW_WatchmanCloak",
    0.32,
    1.52,
    0.50,
    0.45,
    0.275,
    0.25,
    math.radians(62),
    12,
    36,
    0.12,
    CLOTH,
)
mantle = cloth_shell(
    "SM_AW_WatchmanMantle",
    1.29,
    1.57,
    0.42,
    0.37,
    0.215,
    0.19,
    math.radians(48),
    5,
    32,
    0.07,
    CLOTH,
)
for vert in mantle.data.vertices:
    if vert.co.z < 1.31:
        vert.co.z += 0.028 * math.sin(vert.co.x * 19.0 + vert.co.y * 13.0)

# Open cowl and a small front brim. The geometry sits in centimetres after UE import.
hood_verts = []
hood_faces = []
hood_rings = [
    (1.56, 0.24, 0.22),
    (1.63, 0.25, 0.23),
    (1.72, 0.23, 0.21),
    (1.82, 0.18, 0.17),
    (1.90, 0.10, 0.10),
    (1.96, 0.025, 0.03),
]
hood_gap = math.radians(78)
hood_segments = 28
for ring, (z, rx, ry) in enumerate(hood_rings):
    for segment in range(hood_segments + 1):
        angle = hood_gap * 0.5 + (2.0 * math.pi - hood_gap) * segment / hood_segments
        fold = 1.0 + 0.05 * math.sin(angle * 9.0 + ring * 1.7)
        hood_verts.append(
            (rx * fold * math.cos(angle), ry * fold * math.sin(angle), z + 0.006 * math.sin(angle * 13.0))
        )
hood_stride = hood_segments + 1
for ring in range(len(hood_rings) - 1):
    for segment in range(hood_segments):
        a = ring * hood_stride + segment
        b = a + 1
        c = a + hood_stride
        d = c + 1
        hood_faces.append((a, c, b))
        hood_faces.append((b, c, d))
mesh_object("SM_AW_WatchmanHood", hood_verts, hood_faces, CLOTH)

brim_verts = []
brim_faces = []
for z, rx, ry in [(1.55, 0.23, 0.21), (1.64, 0.26, 0.235), (1.73, 0.25, 0.225)]:
    for segment in range(9):
        angle = math.radians(-44.0) + math.radians(88.0) * segment / 8.0
        brim_verts.append((rx * math.cos(angle), ry * math.sin(angle), z))
for ring in range(2):
    for segment in range(8):
        a = ring * 9 + segment
        b = a + 1
        c = a + 9
        d = c + 1
        brim_faces.append((a, c, b))
        brim_faces.append((b, c, d))
mesh_object("SM_AW_WatchmanHoodFront", brim_verts, brim_faces, CLOTH)


def wraith_body():
    verts = []
    faces = []
    sections = [
        (-0.72, 1.00, 0.30, 0.34),
        (-0.48, 1.25, 0.34, 0.42),
        (-0.10, 1.42, 0.42, 0.50),
        (0.34, 1.40, 0.40, 0.47),
        (0.62, 1.28, 0.32, 0.38),
    ]
    segments = 28
    for index, (x, z, rx, ry) in enumerate(sections):
        for segment in range(segments + 1):
            angle = 2.0 * math.pi * segment / segments
            yy = ry * math.cos(angle)
            zz = z + rx * math.sin(angle)
            xoff = x + 0.035 * math.sin(angle * 7.0 + index * 1.3)
            if math.sin(angle) < -0.3:
                zz += 0.06 * math.sin(angle * 13.0 + index)
            xoff += 0.07 * math.sin(angle * 9.0 + index * 0.7) * (1.0 if index in (1, 2, 3) else 0.4)
            verts.append((xoff, yy, zz))
    stride = segments + 1
    for index in range(len(sections) - 1):
        for segment in range(segments):
            a = index * stride + segment
            b = a + 1
            c = a + stride
            d = c + 1
            faces.append((a, c, b))
            faces.append((b, c, d))
    return mesh_object("SM_AW_WraithBody", verts, faces, RAG)


def wraith_head():
    verts = []
    faces = []
    rings = [
        (0.38, 1.33, 0.30, 0.34),
        (0.60, 1.46, 0.28, 0.33),
        (0.78, 1.62, 0.20, 0.25),
        (0.84, 1.78, 0.075, 0.13),
        (0.82, 1.91, 0.015, 0.035),
    ]
    gap = math.radians(95)
    segments = 22
    for index, (x, z, rx, ry) in enumerate(rings):
        for segment in range(segments + 1):
            angle = gap * 0.5 + (2.0 * math.pi - gap) * segment / segments
            fold = 1.0 + 0.07 * math.sin(angle * 8.0 + index)
            verts.append(
                (x + rx * fold * math.cos(angle), ry * fold * math.sin(angle), z + 0.02 * math.sin(angle * 11.0))
            )
    stride = segments + 1
    for index in range(len(rings) - 1):
        for segment in range(segments):
            a = index * stride + segment
            b = a + 1
            c = a + stride
            d = c + 1
            faces.append((a, c, b))
            faces.append((b, c, d))
    return mesh_object("SM_AW_WraithHead", verts, faces, RAG)


def wraith_limb(name, length, top_radius, bottom_radius, segments=22, rings=7):
    verts = []
    faces = []
    for ring in range(rings + 1):
        t = ring / rings
        z = -length * t
        radius = top_radius + (bottom_radius - top_radius) * t
        for segment in range(segments + 1):
            angle = 2.0 * math.pi * segment / segments
            ragged = 0.035 * (1.0 + math.sin(angle * 7.0 + ring * 2.1)) * t
            verts.append(
                (
                    radius * math.cos(angle) * (1.0 + 0.10 * math.sin(angle * 5.0 + ring)),
                    radius * math.sin(angle) * (1.0 + 0.10 * math.cos(angle * 6.0 + ring)),
                    z - ragged,
                )
            )
    stride = segments + 1
    for ring in range(rings):
        for segment in range(segments):
            a = ring * stride + segment
            b = a + 1
            c = a + stride
            d = c + 1
            faces.append((a, c, b))
            faces.append((b, c, d))
    base = len(verts)
    tip_z = -length
    for segment in range(segments + 1):
        angle = 2.0 * math.pi * segment / segments
        verts.append(
            (
                math.cos(angle) * bottom_radius * 0.75,
                math.sin(angle) * bottom_radius * 0.75,
                tip_z - 0.10 - 0.08 * abs(math.sin(angle * 9.0)),
            )
        )
    for segment in range(segments):
        a = rings * stride + segment
        b = a + 1
        c = base + segment
        d = base + segment + 1
        faces.append((a, c, b))
        faces.append((b, c, d))
    return mesh_object(name, verts, faces, RAG)


wraith_body()
wraith_head()
wraith_limb("SM_AW_WraithUpperLeg", 0.66, 0.15, 0.11)
wraith_limb("SM_AW_WraithLowerLeg", 0.64, 0.12, 0.075)

for obj in list(bpy.context.scene.objects):
    if obj.type != "MESH":
        continue
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    obj.select_set(False)

for obj in bpy.context.scene.objects:
    obj.select_set(obj.type == "MESH")
bpy.ops.export_scene.gltf(
    filepath=str(OUT),
    export_format="GLB",
    use_selection=True,
    export_apply=False,
    export_yup=True,
)
print(f"CHARACTER_AUX_EXPORTED {OUT}")
for obj in bpy.context.scene.objects:
    if obj.type == "MESH":
        print(
            "CHARACTER_AUX_MESH",
            obj.name,
            "verts",
            len(obj.data.vertices),
            "polys",
            len(obj.data.polygons),
            "bounds",
            tuple(round(v, 3) for v in obj.dimensions),
        )
