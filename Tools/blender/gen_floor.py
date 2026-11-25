"""Generate the courtyard flagstone floor for the concept/03 slice.

Run:  Blender -b --factory-startup --python Tools/blender/gen_floor.py -- <out.fbx>

Coordinates: Blender is Z-up in metres. We map sim (x east, z north, y up) to Blender as
    bx = sim_x, by = sim_z, bz = sim_y
so the glTF exporter (+Y up) turns it into x, y=up, -z=north. UE import then re-maps (see docs).
Flags are irregular rectangles 0.5-1.2 m on a side, bevelled, with per-flag height jitter <= 1.5 cm,
laid in running-bond rows with joint widths of 1.5-4 cm. Each flag gets a world-space UV so one
4K scan tiles without repeating at the flag scale.
"""
import bpy, bmesh, math, random, sys

out = sys.argv[sys.argv.index("--") + 1]
rng = random.Random(1123)

# Footprint of the visible main court in sim metres (x0, z0, x1, z1). Skip the well disc and chapel platform.
X0, Z0, X1, Z1 = -10.5, 10.8, 10.0, 29.0
WELL = (3.0, 13.0, 1.9)  # x, z, radius incl. curb ring where flags stop

bpy.ops.wm.read_factory_settings(use_empty=True)
mesh = bpy.data.meshes.new("Flags")
obj = bpy.data.objects.new("CourtyardFlags", mesh)
bpy.context.collection.objects.link(obj)
bm = bmesh.new()
uv = bm.loops.layers.uv.new("UVMap")

UV_TILE = 2.4  # metres of floor per texture repeat (the scan shows ~2 flags per tile)


def add_flag(x0, y0, x1, y1, h):
    """One bevelled slab: top at height h, bottom at -0.25, 5 mm chamfer faked with an inset top ring."""
    c = 0.012
    ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    top_in = [(x0 + c, y0 + c), (x1 - c, y0 + c), (x1 - c, y1 - c), (x0 + c, y1 - c)]
    tilt = rng.uniform(-0.006, 0.006)
    def ht(px, py):
        return h + tilt * ((px - x0) / max(x1 - x0, 1e-3) - 0.5) + rng.uniform(-0.002, 0.002)
    vb = [bm.verts.new((px, py, -0.25)) for px, py in ring]
    vm = [bm.verts.new((px, py, h - 0.012)) for px, py in ring]
    vt = [bm.verts.new((px, py, ht(px, py))) for px, py in top_in]
    made = []
    def face(vs):
        f = bm.faces.new(vs); f.smooth = False; made.append(f); return f
    for i in range(4):
        j = (i + 1) % 4
        face([vb[i], vb[j], vm[j], vm[i]])       # sides
        face([vm[i], vm[j], vt[j], vt[i]])       # chamfer
    top = face(vt[::-1][::-1])                   # top
    # UVs for the faces of THIS flag only (earlier flags keep theirs): top = world xy, sides/chamfer wrap with z
    for fc in made:
        for l in fc.loops:
            if fc is top:
                l[uv].uv = (l.vert.co.x / UV_TILE, l.vert.co.y / UV_TILE)
            else:
                l[uv].uv = ((l.vert.co.x + l.vert.co.y) / UV_TILE, l.vert.co.z / UV_TILE)


y = Z0
row = 0
while y < Z1 - 0.3:
    depth = rng.uniform(0.55, 1.15)
    depth = min(depth, Z1 - y)
    x = X0 + rng.uniform(-0.3, 0.0) * (row % 2)
    while x < X1 - 0.2:
        w = rng.uniform(0.6, 1.45)
        x1 = min(x + w, X1)
        j = rng.uniform(0.015, 0.04)
        fx0, fx1 = max(x, X0) + j / 2, x1 - j / 2
        fy0, fy1 = y + j / 2, y + depth - j / 2
        cx, cy = (fx0 + fx1) / 2, (fy0 + fy1) / 2
        in_well = math.hypot(cx - WELL[0], cy - WELL[1]) < WELL[2]
        if not in_well and fx1 - fx0 > 0.2:
            # a few flags are sunken/worn; a few are replaced by slightly different height
            h = rng.uniform(-0.012, 0.012) - (0.012 if rng.random() < 0.12 else 0)
            add_flag(fx0, fy0, fx1, fy1, h)
        x = x1
    y += depth
    row += 1

bmesh.ops.triangulate(bm, faces=bm.faces[:])  # tangents are only valid on triangulated/quad-only meshes
bm.to_mesh(mesh); bm.free()
mat = bpy.data.materials.new("M_Flagstone"); obj.data.materials.append(mat)
# UE imports FBX through this toolset (glTF is not accepted by StaticMeshTools.import_file).
# Vertices are baked in centimetres. UE import maps Blender (x east, y north) to UE (X east, Y = -north).
obj.select_set(True); bpy.context.view_layer.objects.active = obj
# Vertices stay in metres. UE's FBX importer multiplies by the file's unit factor (Blender writes 100 for a
# metre scene), so global_scale must stay 1.0 for the mesh to land in centimetres. Measured: scale 100 gave 1/100 size.
bpy.ops.export_scene.fbx(filepath=out, use_selection=True, global_scale=1.0, apply_unit_scale=True,
                         apply_scale_options="FBX_SCALE_NONE", axis_forward="-Y", axis_up="Z",
                         mesh_smooth_type="FACE", use_tspace=True, add_leaf_bones=False)
print("FLOOR_OK", len(mesh.polygons), "faces ->", out)
