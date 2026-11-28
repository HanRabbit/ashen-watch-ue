"""Course-laid ashlar walls for the concept/03 slice.

Run:  Blender -b --factory-startup --python Tools/blender/gen_walls.py -- <level.json> <out.fbx>

Reads the sim boxes exported by Tools/export-slice.mjs and lays blocks on the four vertical faces of every large
free-standing wall that the reference camera can see. Blender coords: bx = sim_x, by = sim_z, bz = sim_y (metres).
Each block is a bevelled slab proud of the wall plane by 0-2.5 cm with a 1.2 cm joint, random per-block UV offset so a
single scan does not repeat, and a cap on top.
"""
import bpy, bmesh, json, math, random, sys
from mathutils import Vector

src, out = sys.argv[sys.argv.index("--") + 1:][:2]
data = json.load(open(src))
rng = random.Random(7741)
cam = data["camera"]
CX, CY, CZ = cam["pos"]
LX, LY, LZ = cam["look"]
fwd = Vector((LX - CX, LY - CY, LZ - CZ)).normalized()
HFOV = 2 * math.atan(math.tan(math.radians(55) / 2) * 16 / 9)
SKIP = {"cellar", "store", "passage", "northIron", "slopeRail", "rail", "holeGuard", "northWood", "balustrade", "partitionLow", "northSill"}
TILE = 3.0  # metres of scan per texture repeat


def visible(b):
    for x in (b["x0"], b["x1"]):
        for z in (b["z0"], b["z1"]):
            for y in (b["y0"], b["h"]):
                v = Vector((x - CX, y - CY, z - CZ))
                if v.dot(fwd) < 0.3:
                    continue
                a = math.atan2(v.x, v.z) - math.atan2(fwd.x, fwd.z)
                a = (a + math.pi) % (2 * math.pi) - math.pi
                if abs(a) < HFOV / 2 + 0.05:
                    return True
    return False


walls = [b for b in data["walls"] if b["y0"] >= 0 and b["h"] - b["y0"] >= 1.5
         and (b["x1"] - b["x0"]) * (b["z1"] - b["z0"]) > 0.8 and b["tag"] not in SKIP and visible(b)]
print("WALLS selected", len(walls))

bpy.ops.wm.read_factory_settings(use_empty=True)
mesh = bpy.data.meshes.new("Walls")
obj = bpy.data.objects.new("CourtWalls", mesh)
bpy.context.collection.objects.link(obj)
bm = bmesh.new()
uv = bm.loops.layers.uv.new("UVMap")
J = 0.012  # joint
CH = 0.014  # chamfer


def block(o, u, n, a0, a1, b0, b1, prot):
    """Slab on a wall face. o: face origin (xy), u: unit along face (xy), n: unit outward (xy).
    a: along u, b: height (z), prot: how far it stands proud of the face plane."""
    def P(a, b, c):
        return bm.verts.new((o[0] + u[0] * a + n[0] * c, o[1] + u[1] * a + n[1] * c, b))
    ring = [(a0, b0), (a1, b0), (a1, b1), (a0, b1)]
    inner = [(a0 + CH, b0 + CH), (a1 - CH, b0 + CH), (a1 - CH, b1 - CH), (a0 + CH, b1 - CH)]
    back = [P(a, b, -0.08) for a, b in ring]
    mid = [P(a, b, prot - CH) for a, b in ring]
    front = [P(a, b, prot) for a, b in inner]
    centre = Vector(((a0 + a1) / 2 * u[0] + o[0], (a0 + a1) / 2 * u[1] + o[1], (b0 + b1) / 2))
    faces = [bm.faces.new(front)]
    for i in range(4):
        j = (i + 1) % 4
        faces.append(bm.faces.new([back[i], back[j], mid[j], mid[i]]))
        faces.append(bm.faces.new([mid[i], mid[j], front[j], front[i]]))
    rx, ry = rng.random() * 4, rng.random() * 4
    for f in faces:
        f.smooth = False
        d = f.calc_center_median() - centre
        if f.normal.dot(d) < 0:
            f.normal_flip()
        for l in f.loops:
            p = l.vert.co
            l[uv].uv = (((p.x - o[0]) * u[0] + (p.y - o[1]) * u[1] + p.z * 0.37) / TILE + rx, p.z / TILE + ry)


def face(o, u, n, length, y0, y1):
    b = y0
    while b < y1 - 0.05:
        ch = min(rng.uniform(0.26, 0.44), y1 - b)
        if y1 - (b + ch) < 0.18:
            ch = y1 - b
        a = 0.0
        stagger = rng.uniform(0.0, 0.6)
        first = True
        while a < length - 0.05:
            w = rng.uniform(0.55, 1.35) * (stagger if first and stagger > 0.2 else 1)
            first = False
            w = min(w, length - a)
            if length - (a + w) < 0.3:
                w = length - a
            if w > 0.1:
                block(o, u, n, a + J / 2, a + w - J / 2, b + J / 2, b + ch - J / 2, rng.uniform(0.0, 0.025))
            a += w
        b += ch


for w in walls:
    x0, x1, z0, z1, y0, h = w["x0"], w["x1"], w["z0"], w["z1"], w["y0"], w["h"]
    face((x0, z0), (1, 0), (0, -1), x1 - x0, y0, h)    # south face (towards -z)
    face((x1, z1), (-1, 0), (0, 1), x1 - x0, y0, h)    # north face
    face((x0, z1), (0, -1), (-1, 0), z1 - z0, y0, h)   # west face
    face((x1, z0), (0, 1), (1, 0), z1 - z0, y0, h)     # east face
    cap = [bm.verts.new((x, y, h + 0.02)) for x, y in ((x0, z0), (x1, z0), (x1, z1), (x0, z1))]
    f = bm.faces.new(cap[::-1]); f.smooth = False
    for l in f.loops:
        l[uv].uv = (l.vert.co.x / TILE, l.vert.co.y / TILE)

bmesh.ops.triangulate(bm, faces=bm.faces[:])
bm.to_mesh(mesh); bm.free()
obj.data.materials.append(bpy.data.materials.new("M_Stone"))
obj.select_set(True); bpy.context.view_layer.objects.active = obj
bpy.ops.export_scene.fbx(filepath=out, use_selection=True, global_scale=1.0, apply_unit_scale=True,
                         apply_scale_options="FBX_SCALE_NONE", axis_forward="-Y", axis_up="Z",
                         mesh_smooth_type="FACE", use_tspace=True, add_leaf_bones=False)
print("WALLS_OK", len(mesh.polygons), "tris ->", out)
