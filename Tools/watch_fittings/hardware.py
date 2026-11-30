"""Blender source for the joinery, lever, hemp line, folded watch bell and door rebates. Metres."""

import bpy, sys, json, math, struct
from pathlib import Path
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Saved/WatchFittings/art"
sys.path.insert(0, str(ROOT / "Tools/morning_bell"))
import build_model as old

old.clear_scene()
old.setup_materials()
MAT = old.MATERIAL_ORDER
IRON, WOOD, ROPE = MAT[2:]
manifest = {}


def put(b, obj, mat):
    bpy.context.view_layer.update()
    b.add_object(obj, mat)
    bpy.data.objects.remove(obj, do_unlink=True)


def beam(b, a, c, w, h, m=WOOD):
    put(b, old.temp_beam_between(a, c, w, h), m)


def box(b, pt, dim, r, m):
    put(b, old.temp_box(pt, dim, r), m)


def pin(b, pt, r, length, axis="X"):
    rot = {"X": (0, math.pi / 2, 0), "Y": (math.pi / 2, 0, 0), "Z": (0, 0, 0)}[axis]
    put(b, old.temp_cylinder(pt, r, length, rot, 24), IRON)


def emit(b):
    obj = b.finish()
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if b.name == "SM_AW_ReplyShell":
        # Cylindrical UV only on the sheet itself; keep the eyelets and studs on
        # their separate iron material and original island mapping. Seam at rear.
        uv = obj.data.uv_layers.active.data
        for poly in obj.data.polygons:
            if poly.material_index != 0:
                continue
            coords = [
                obj.data.vertices[obj.data.loops[i].vertex_index].co
                for i in poly.loop_indices
            ]
            u = [(math.atan2(p.x, p.y) / math.tau + 0.5) % 1 for p in coords]
            if max(u) - min(u) > 0.5:
                u = [v + 1 if v < 0.5 else v for v in u]
            for i, v, p in zip(poly.loop_indices, u, coords):
                uv[i].uv = (v, 1 - max(0, min(1, (-p.z - 0.044) / 0.178)))
    # Use material slot names, not imported section indexes, when assigning the UE scan materials.
    bpy.ops.export_scene.gltf(
        filepath=str(OUT / (b.name + ".glb")),
        export_format="GLB",
        use_selection=True,
        export_materials="PLACEHOLDER",
        export_yup=True,
    )
    slots = [m.name for m in obj.data.materials]
    manifest[b.name] = slots
    bpy.data.objects.remove(obj, do_unlink=True)
    # PLACEHOLDER preserves primitive order but supplies no material IDs. Give the
    # sections distinct names so Interchange cannot merge the wood and iron.
    file = OUT / (b.name + ".glb")
    raw = file.read_bytes()
    n = struct.unpack_from("<I", raw, 12)[0]
    doc = json.loads(raw[20 : 20 + n])
    prims = doc["meshes"][0]["primitives"]
    assert len(prims) == len(slots)
    doc["materials"] = [dict(name=m) for m in slots]
    for i, p in enumerate(prims):
        p["material"] = i
    j = json.dumps(doc).encode()
    j += b" " * (-len(j) % 4)
    tail = raw[20 + n :]
    file.write_bytes(
        struct.pack("<4s4I", b"glTF", 2, 20 + len(j) + len(tail), len(j), 0x4E4F534A)
        + j
        + tail
    )


b = old.MeshBuilder("SM_AW_SextonCorbels")
for x in (-0.32, 0.32):
    # Corbels enter the stone itself. Cross pin, drawbored brace, wall plate; no solid board over the hinge.
    beam(b, (x, -0.055, -0.014), (x, 0.63, -0.014), 0.087, 0.105)
    beam(b, (x, 0.57, -0.39), (x, 0.045, -0.069), 0.059, 0.065)
    box(b, (x, 0.549, -0.16), (0.121, 0.046, 0.48), 0.006, IRON)
    for z in (0.04, -0.34):
        pin(b, (x, 0.513, z), 0.021, 0.047, "Y")
    box(b, (x, -0.005, 0.043), (0.094, 0.094, 0.039), 0.006, IRON)
    pin(b, (x, 0.097, -0.037), 0.011, 0.103)
pin(b, (0, 0, 0), 0.025, 0.785)
emit(b)
b = old.MeshBuilder("SM_AW_SextonSaddle")
box(b, (0, 0, -0.017), (0.50, 0.106, 0.108), 0.014, WOOD)
for x in (-0.078, 0.078):
    box(b, (x, 0, 0.023), (0.031, 0.13, 0.035), 0.004, IRON)
    for y in (-0.047, 0.047):
        beam(b, (x, y, 0.03), (x * 0.80, y * 0.65, -0.198), 0.024, 0.020, IRON)
    pin(b, (x, 0, -0.176), 0.014, 0.098, "Y")
beam(b, (-0.212, 0.07, 0.011), (-0.212, -0.29, -0.08), 0.034, 0.043, WOOD)
pin(b, (-0.212, -0.282, -0.079), 0.014, 0.052)
emit(b)
b = old.MeshBuilder("SM_AW_SextonLine")
for strand in range(3):
    path = []
    for i in range(161):
        t = i / 160
        a = math.tau * (t * 22 + strand / 3)
        path.append(
            (
                0.0047 * math.cos(a) + 0.014 * math.sin(t * 3.1),
                0.0047 * math.sin(a),
                -1.225 * t,
            )
        )
    old.add_tube(b, path, 0.0045, 8, ROPE)
# Spliced pear-shaped pull eye, not two disjoint metal-looking rings.
path = [
    (
        0.059 * math.sin(a) * (0.73 - 0.24 * math.cos(a)),
        0.003 * math.cos(a),
        -1.247 + 0.082 * math.cos(a),
    )
    for a in [math.tau * i / 72 for i in range(73)]
]
old.add_tube(b, path, 0.009, 10, ROPE)
for i in range(5):
    put(b, old.temp_torus((0.004, 0, -1.177 - 0.008 * i), 0.012, 0.0038), ROPE)
emit(b)
# A bent and riveted iron sheet, with a rolled seam. Oval but flatter broad cheeks,
# open underside, separate material on the interior, visibly different from the cast bronze bell.
b = old.MeshBuilder("SM_AW_ReplyShell")
N = 72
rings = []
for rx, ry, z in [
    (0.007, 0.006, -0.044),
    (0.052, 0.031, -0.048),
    (0.070, 0.040, -0.066),
    (0.089, 0.053, -0.144),
    (0.103, 0.063, -0.212),
    (0.104, 0.064, -0.218),
    (0.101, 0.061, -0.222),
    (0.096, 0.056, -0.216),
    (0.085, 0.047, -0.150),
    (0.063, 0.034, -0.069),
    (0.047, 0.026, -0.054),
    (0.007, 0.006, -0.051),
]:
    ring = []
    for i in range(N):
        a = math.tau * i / N
        cs, sn = math.cos(a), math.sin(a)
        dr = 1 + 0.010 * math.sin(5 * a + 11 * z)
        ring.append(
            (
                rx * math.copysign(abs(cs) ** 0.68, cs) * dr,
                ry * math.copysign(abs(sn) ** 0.68, sn) * dr,
                z + 0.0025 * math.sin(3 * a) * max(0, -z - 0.065) / 0.157,
            )
        )
    rings.append(ring)
verts = sum(rings, [])
faces = [
    (j * N + i, j * N + (i + 1) % N, (j + 1) * N + (i + 1) % N, (j + 1) * N + i)
    for j in range(len(rings) - 1)
    for i in range(N)
]
b.add_mesh(verts, faces, MAT[1], True)
for sign in (-1, 1):
    beam(b, (sign * 0.010, 0, -0.046), (sign * 0.016, 0, -0.008), 0.012, 0.012, IRON)
# Folded lap on the player-facing left cheek, three peened studs proud of it.
old.add_tube(
    b,
    [
        (-0.042, -0.026, -0.052),
        (-0.056, -0.036, -0.074),
        (-0.077, -0.049, -0.15),
        (-0.089, -0.054, -0.211),
    ],
    0.0035,
    9,
    IRON,
)
for x, y, z in [
    (-0.059, -0.038, -0.088),
    (-0.072, -0.046, -0.143),
    (-0.085, -0.052, -0.193),
]:
    pin(b, (x, y, z), 0.005, 0.008, "Y")
for x in (-0.014, 0.014):
    put(
        b,
        old.temp_torus(
            (x, 0, 0), 0.011, 0.0036, axis="X", major_segments=24, minor_segments=8
        ),
        IRON,
    )
emit(b)
b = old.MeshBuilder("SM_AW_ReplyTongue")
old.add_tube(b, [(0, 0, 0), (0.002, 0, -0.09), (0.007, 0.001, -0.147)], 0.004, 10, IRON)
put(b, old.temp_ico((0.008, 0.001, -0.156), 0.015, (0.82, 0.79, 1.25)), IRON)
emit(b)
b = old.MeshBuilder("SM_AW_ReplyFork")
# One bent backstay with a pinned, forked terminal; a two-hole shoe bolts
# directly onto the rail. No miniature copy of the courtyard's timber frame.
box(b, (-0.134, 0, 0.006), (0.098, 0.095, 0.017), 0.004, IRON)
for x in (-0.163, -0.105):
    pin(b, (x, -0.024, 0.014), 0.008, 0.014, "Z")
profile = [
    (-0.144, 0, 0.012),
    (-0.144, 0, 0.20),
    (-0.14, 0, 0.28),
    (-0.132, 0, 0.322),
    (-0.111, 0, 0.348),
    (-0.077, 0, 0.36),
    (-0.04, 0, 0.359),
    (-0.023, 0, 0.35),
    (-0.023, 0, 0.326),
]
old.add_tube(b, profile, 0.0115, 10, IRON)
beam(b, (-0.139, 0, 0.22), (-0.065, 0, 0.356), 0.009, 0.014, IRON)
# Pin is cantilevered from the fork through both crown eyes.
pin(b, (0.000, 0, 0.326), 0.007, 0.072)
pin(b, (0.034, 0, 0.326), 0.011, 0.006)
emit(b)
# Fixed U-shaped rebate: single continuous mesh, no coincident caps between voussoirs.
for name, path in json.loads((OUT / "stops.json").read_text()).items():
    b = old.MeshBuilder("SM_AW_" + name + "Rebate")
    v = []
    f = []
    width = 0.15 if name == "Gate" else 0.135
    for i, (x, z) in enumerate(path):
        prv = Vector(path[max(0, i - 1)])
        nxt = Vector(path[min(i + 1, len(path) - 1)])
        t = (nxt - prv).normalized()
        n = Vector((-t.y, t.x))
        x /= 100
        z /= 100
        for w, d in [
            (0, -0.022),
            (0.003, -0.029),
            (width, -0.029),
            (width, 0.029),
            (0.003, 0.029),
            (0, 0.023),
        ]:
            v.append((x + w * n.x, d, z + w * n.y))
    for j in range(len(path) - 1):
        for k in range(6):
            f.append(
                (6 * j + k, 6 * j + (k + 1) % 6, 6 * j + 6 + (k + 1) % 6, 6 * j + 6 + k)
            )
    f += [tuple(range(5, -1, -1)), tuple(range(len(v) - 6, len(v)))]
    b.add_mesh(v, f, WOOD)
    emit(b)
(OUT / "slots.json").write_text(json.dumps(manifest, indent=2))
