"""Gothic west facade of the chapel for the concept/03 slice.

Run: Blender -b --factory-startup --python Tools/blender/gen_chapel.py -- <out.fbx>

Sim coords (x east, z north, y up) map to Blender as bx = sim_x, by = sim_z, bz = sim_y.
The facade plane sits at x = 13.5 m (the chapel's west wall) and faces -x, toward the courtyard.
Parts: ashlar wall with a pointed-arch doorway cut out, stepped arch mouldings, a rose window above,
two corner buttresses with pinnacles, a steep gable and its coping, and the three entrance steps.
"""
import bpy, bmesh, math, random, sys
from mathutils import Vector

out = sys.argv[sys.argv.index("--") + 1]
rng = random.Random(4242)

X = 13.5          # facade plane (west face of the chapel)
Z0, Z1 = 10.5, 22.5  # north-south extent
TOP = 7.0         # wall head
PEAK = 11.2       # gable apex
TH = 0.5          # wall thickness
DOOR_W, DOOR_H = 1.8, 3.2
DOOR_C = 16.5
UVT = 3.0

bpy.ops.wm.read_factory_settings(use_empty=True)
mesh = bpy.data.meshes.new("Chapel"); obj = bpy.data.objects.new("ChapelFacade", mesh)
bpy.context.collection.objects.link(obj)
bm = bmesh.new(); uvl = bm.loops.layers.uv.new("UVMap")
J, CH = 0.012, 0.014


def quad(pts, uv_scale=UVT, off=(0, 0)):
    vs = [bm.verts.new(p) for p in pts]
    f = bm.faces.new(vs); f.smooth = False
    for l in f.loops:
        p = l.vert.co
        l[uvl].uv = (p.y / uv_scale + off[0], p.z / uv_scale + off[1])
    return f


def box(x0, z0, x1, z1, y0, y1):
    """Axis-aligned box with UV-mapped faces (y north, z up, x east)."""
    p = lambda x, y, z: (x, y, z)
    verts = [p(x0, z0, y0), p(x1, z0, y0), p(x1, z1, y0), p(x0, z1, y0),
             p(x0, z0, y1), p(x1, z0, y1), p(x1, z1, y1), p(x0, z1, y1)]
    v = [bm.verts.new(q) for q in verts]
    idx = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    for a, b, c, d in idx:
        f = bm.faces.new([v[a], v[b], v[c], v[d]]); f.smooth = False
        f.normal_update()
        ctr = f.calc_center_median()
        if f.normal.dot(ctr - Vector(((x0 + x1) / 2, (z0 + z1) / 2, (y0 + y1) / 2))) < 0:
            f.normal_flip()
        for l in f.loops:
            q = l.vert.co
            l[uvl].uv = ((q.y + q.z) / UVT, q.x / UVT)


def ashlar(plane_x, z0, z1, y0, y1, depth, skip=None):
    """Course-laid blocks on a vertical plane facing -x, standing `depth` proud. skip(zc, yc) drops a block."""
    b = y0
    while b < y1 - 0.06:
        h = min(rng.uniform(0.28, 0.44), y1 - b)
        if y1 - (b + h) < 0.2:
            h = y1 - b
        z = z0 + (rng.uniform(0, 0.7) if b != y0 else 0)
        while z < z1 - 0.06:
            w = min(rng.uniform(0.55, 1.3), z1 - z)
            if z1 - (z + w) < 0.3:
                w = z1 - z
            if w > 0.12 and not (skip and skip(z + w / 2, b + h / 2)):
                d = depth * rng.uniform(0.6, 1.0)
                box(plane_x - d, z + J / 2, plane_x, z + w - J / 2, b + J / 2, b + h - J / 2)
            z += w
        b += h


def arch_points(cx, half, spring, peak, steps=10):
    """Two-centred pointed arch. Returns (z, y) samples from the left springer, over the apex, to the right springer."""
    rise = peak - spring
    r = (half ** 2 + rise ** 2) / (2 * half)      # arc radius
    # left half: circle centred right of the left springer; right half the mirror
    lc_z, lc_y = cx - half + r, spring
    rc_z, rc_y = cx + half - r, spring
    a_left = math.pi                                     # left springer, seen from lc
    a_apex = math.atan2(rise, lc_z - cx) if abs(lc_z - cx) > 1e-6 else math.pi / 2
    pts = []
    for i in range(steps + 1):
        t = i / steps
        ang = a_left + (a_apex - a_left) * t
        pts.append((lc_z + r * math.cos(ang), lc_y + r * math.sin(ang)))
    for i in range(1, steps + 1):
        t = i / steps
        ang = (math.pi - a_apex) + (0.0 - (math.pi - a_apex)) * t
        pts.append((rc_z + r * math.cos(ang), rc_y + r * math.sin(ang)))
    return pts


def arch_frame(cx, half, spring, peak, width, depth, rings=3):
    for k in range(rings):
        hw = half + width * (k + 1) / rings
        d = depth * (1 - k * 0.22)
        pts = arch_points(cx, hw, spring, peak + width * (rings - k) / rings * 0.9)
        # outer ring of the moulding as a thin extruded strip
        for i in range(len(pts) - 1):
            (z0, y0), (z1, y1) = pts[i], pts[i + 1]
            box(X - d, z0, X, z1 if z1 > z0 else z0 + 0.02, y0 - 0.09, y0 + 0.09)


# ---- west wall with the doorway and the rose opening ------------------------------------------
def in_door(zc, yc):
    return abs(zc - DOOR_C) < DOOR_W / 2 + 0.15 and yc < DOOR_H + 1.15

def in_rose(zc, yc):
    return (zc - DOOR_C) ** 2 + (yc - 5.35) ** 2 < 1.55 ** 2

ashlar(X, Z0, Z1, 0.45, TOP, TH, lambda zc, yc: in_door(zc, yc) or in_rose(zc, yc))
# solid backing so nothing shows through the joints
box(X, Z0, X + 0.06, Z1, 0.45, TOP)

# ---- gable: a real triangular wall above TOP (two triangles + edge band) -------------------
def tri_wall(xa, xb, z0, z1, ybot, ypeak):
    v = [bm.verts.new(p) for p in ((xa, z0, ybot), (xa, z1, ybot), (xa, DOOR_C, ypeak),
                                   (xb, z0, ybot), (xb, z1, ybot), (xb, DOOR_C, ypeak))]
    for face in ((v[0], v[1], v[2]), (v[5], v[4], v[3]), (v[0], v[3], v[4], v[1]), (v[1], v[4], v[5], v[2]), (v[2], v[5], v[3], v[0])):
        f = bm.faces.new(face); f.smooth = False
        for l in f.loops:
            q = l.vert.co
            l[uvl].uv = ((q.y + q.z) / UVT, q.x / UVT)

tri_wall(X, X + TH, Z0 + TH, Z1 - TH, TOP, PEAK)

# ---- roof: two sloping planes over the chapel nave (z in [Z0, Z1], x in [X, 30.5]) ----------
def roof_half(x0, z0, x1, z1, y_eave, y_ridge, up):
    """One sloping roof plane from the eave edge (z0) to the ridge (z1), with a tile-scale UV."""
    steps = 14
    for i in range(steps):
        t0, t1 = i / steps, (i + 1) / steps
        za = z0 + (z1 - z0) * t0
        zb = z0 + (z1 - z0) * t1
        ya = y_eave + (y_ridge - y_eave) * t0
        yb = y_eave + (y_ridge - y_eave) * t1
        th = 0.16
        v = [bm.verts.new(p) for p in ((x0, za, ya), (x1, za, ya), (x1, zb, yb), (x0, zb, yb),
                                       (x0, za, ya - th), (x1, za, ya - th), (x1, zb, yb - th), (x0, zb, yb - th))]
        for face in ((v[0], v[1], v[2], v[3]), (v[7], v[6], v[5], v[4]), (v[0], v[4], v[5], v[1]),
                     (v[1], v[5], v[6], v[2]), (v[2], v[6], v[7], v[3]), (v[3], v[7], v[4], v[0])):
            f = bm.faces.new(face); f.smooth = False
            for l in f.loops:
                q = l.vert.co
                l[uvl].uv = ((q.x + q.y) / 2.0, (q.z + q.y) / 2.0)

RIDGE = 11.0
roof_half(X + TH, Z1 - TH, 30.5, DOOR_C, TOP + 0.05, RIDGE, True)     # south slope
roof_half(X + TH, Z0 + TH, 30.5, DOOR_C, TOP + 0.05, RIDGE, True)     # north slope
# ridge cap
box(X + TH, DOOR_C - 0.09, 30.5, DOOR_C + 0.09, RIDGE - 0.05, RIDGE + 0.16)

# ---- doorway -------------------------------------------------------------------------------
arch_frame(DOOR_C, DOOR_W / 2 + 0.12, DOOR_H, 4.35, 0.55, 0.20, rings=3)
box(X - 0.22, DOOR_C - DOOR_W / 2, X - 0.02, DOOR_C + DOOR_W / 2, 0.45, DOOR_H)      # door slab
for k in range(9):                                                                    # planks
    zz = DOOR_C - DOOR_W / 2 + (k + 0.5) * DOOR_W / 9
    box(X - 0.26, zz - 0.02, X - 0.21, zz + 0.02, 0.5, DOOR_H - 0.1)

# ---- rose window ---------------------------------------------------------------------------
CY, CZ, R = 5.35, DOOR_C, 1.55
ring = []
for i in range(24):
    a = 2 * math.pi * i / 24
    ring.append((CY + R * math.cos(a), CZ + R * math.sin(a)))
for i in range(24):
    a0, a1 = 2 * math.pi * i / 24, 2 * math.pi * (i + 1) / 24
    box(X - 0.18, min(ring[i][1], ring[(i + 1) % 24][1]) - 0.02, X - 0.10,
        max(ring[i][1], ring[(i + 1) % 24][1]) + 0.02,
        min(ring[i][0], ring[(i + 1) % 24][0]), max(ring[i][0], ring[(i + 1) % 24][0]))
for k in range(12):                                            # tracery spokes
    a = 2 * math.pi * k / 12
    box(X - 0.14, CZ - 0.035, X - 0.10, CZ + 0.035, CY, CY + R * 0.95)
box(X - 0.09, CZ - R, X - 0.02, CZ + R, CY - 0.03, CY + 0.03)   # horizontal transom
box(X - 0.09, CZ - 0.03, X - 0.02, CZ + 0.03, CY, CY + R)

# ---- corner buttresses with pinnacles ---------------------------------------------------------
for zc in (Z0 + 0.35, Z1 - 0.35):
    for k in range(3):
        d = 0.75 - k * 0.22
        w = 0.42 - k * 0.08
        y0 = 0.45 + k * 3.2
        box(X - TH - d, zc - w, X - TH + 0.02, zc + w, y0, y0 + 3.2 if k < 2 else TOP + 0.9)
    # pinnacle
    for k in range(6):
        t = k / 6
        w = 0.34 * (1 - t)
        box(X - TH - 0.55 - w, zc - w, X - TH - 0.35 + w, zc + w, TOP + 0.9 + k * 0.32, TOP + 1.22 + k * 0.32)

# ---- gable coping and cross ---------------------------------------------------------------------------
for i in range(16):
    t0, t1 = i / 16, (i + 1) / 16
    z0 = Z1 - (Z1 - Z0) * t0
    z1 = Z1 - (Z1 - Z0) * t1
    y0 = PEAK - (PEAK - TOP) * (1 - t0)
    y1 = PEAK - (PEAK - TOP) * (1 - t1)
    box(X - 0.18, min(z0, z1), X + 0.55, max(z0, z1), min(y0, y1) - 0.12, min(y0, y1) + 0.14)
box(X - 0.10, DOOR_C - 0.05, X + 0.10, DOOR_C + 0.05, PEAK, PEAK + 0.75)
box(X - 0.10, DOOR_C - 0.32, X + 0.10, DOOR_C + 0.32, PEAK + 0.45, PEAK + 0.55)

# ---- three entrance steps in front (west) ----------------------------------------------------------
for k in range(3):
    box(X - TH - 0.55 + k * 0.55, DOOR_C - 1.15, X - TH, DOOR_C + 1.15, 0.45 - (k + 1) * 0.15, 0.45 - k * 0.15)

bmesh.ops.triangulate(bm, faces=bm.faces[:])
bm.to_mesh(mesh); bm.free()
obj.data.materials.append(bpy.data.materials.new("M_Chapel"))
obj.select_set(True); bpy.context.view_layer.objects.active = obj
bpy.ops.export_scene.fbx(filepath=out, use_selection=True, global_scale=1.0, apply_unit_scale=True,
                         apply_scale_options="FBX_SCALE_NONE", axis_forward="-Y", axis_up="Z",
                         mesh_smooth_type="FACE", use_tspace=True, add_leaf_bones=False)
print("CHAPEL_OK", len(mesh.polygons), "tris")
