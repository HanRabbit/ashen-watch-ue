"""Retessellate only selected authored planar faces, in metres, on the shipped architecture.
Outputs one offline render LOD, not a raised overlay. UVs, slot identity, untouched primitives
and original collision remain separate. Do not substitute albedo intensity for surface height.
"""

import hashlib
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, map_coordinates
from scipy.spatial import Delaunay

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [
    str(ROOT / "Tools/cinematic_chapel_daylight"),
    str(ROOT / "Tools/cinematic_geometry"),
]
from inspect_chapel_windows import accessor, read_glb
from split_three_sections import write_glb, placeholder_material

S = ROOT / "SourceArt/surface_depth"
OUT = ROOT / "Saved/SurfaceDepth"
OUT.mkdir(exist_ok=True)
SOURCE = ROOT / "SourceArt/three/architecture.glb"
doc, blob = read_glb(SOURCE)
SCANS = {6: "medieval_blocks_03", 7: "rustic_stone_wall_02", 15: "worn_tile_floor"}
# Read the grade values from the same authored instance recipe: a single StaticMeshComponent
# has zero PerInstanceRandom. The rotation origin is UV0=(.5,.5), NOT a per-tile random offset.
UV_INFO = {
    6: ("MI_AW_Scene_Arch06_Ashlar", 1.125, 0.6),
    7: ("MI_AW_Scene_Arch07_RoughStone", 2.25, 1.0),
}


def texuv(uv, mat):
    if mat == 15:
        return uv
    name, scale, span = UV_INFO[mat]
    h = hashlib.sha256(name.encode()).digest()
    a = np.deg2rad((h[0] / 255 * 2 - 1) * 0.35 * span)
    c, s = np.cos(a), np.sin(a)
    return (
        (uv - 0.5) @ np.array([[c, s], [-s, c]]) * scale
        + 0.5
        + np.array([h[7], h[11]]) / 255
    )


def sstep(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def normal_height(name):
    # Periodic least-squares surface from the scan's OpenGL tangent gradients. Image rows
    # increase downward, so dh/du=-Nx/Nz while dh/drow=+Ny/Nz. DC has no defined height.
    im = Image.open(
        ROOT / "SourceArt/cinematic_surfaces" / name / (name + "_nor.jpg")
    ).convert("RGB")
    n = np.asarray(im, float) / 127.5 - 1
    sx = -n[..., 0] / np.maximum(0.24, n[..., 2])
    sy = n[..., 1] / np.maximum(0.24, n[..., 2])
    ny, nx = sx.shape
    kx = 2 * np.pi * np.fft.fftfreq(nx)[None, :]
    ky = 2 * np.pi * np.fft.fftfreq(ny)[:, None]
    kk = kx * kx + ky * ky
    kk[0, 0] = 1
    z = -1j * (kx * np.fft.fft2(sx) + ky * np.fft.fft2(sy)) / kk
    z[0, 0] = 0
    h = np.fft.ifft2(z).real
    # Very long wavelength offsets caused by tangent/scan bias should not bend an entire wall.
    return h - 0.90 * gaussian_filter(h, 38, mode="wrap")


fields = {}
health = {}
for k, name in SCANS.items():
    im = np.asarray(Image.open(S / (name + "_height.png")), float)
    source = "16-bit scan"
    if np.ptp(im) == 0:
        assert k == 6
        im = normal_height(name)
        source = "integrated tangent normal (constant source height rejected)"
    fine = gaussian_filter(im, 2.6 if k == 15 else 2.8, mode="wrap")
    broad = gaussian_filter(im, 9.0 if k == 15 else 6.8, mode="wrap")
    h = 0.33 * fine + 0.67 * broad
    p1, p55, p99 = np.percentile(h, [1, 55, 99])
    assert p99 > p1
    h = (h - p55) / (p99 - p1)
    fields[k] = h
    health[k] = {
        "source": source,
        "input_percentiles": [float(p1), float(p55), float(p99)],
    }


def sample(a, uv):
    q = (uv % 1) * np.array([a.shape[1], a.shape[0]]) - 0.5
    return map_coordinates(a, [q[..., 1], q[..., 0]], order=1, mode="grid-wrap")


def fit_floor(p, uv, h):
    # Real scanned flag edges are approximately a quarter-period apart. Each lift/tilt goes
    # to zero in the grouted joint: no discontinuity, repetitive bevel stamp or new dark line.
    q = uv * 4
    cell = np.floor(q)
    f = q - cell
    dist = np.minimum(f, 1 - f)
    face = sstep((np.minimum(dist[..., 0], dist[..., 1]) - 0.010) / 0.070)

    def seed(i):
        v = np.sin(cell[..., 0] * 51.387 + cell[..., 1] * 27.229 + i) * 43758.5453
        return (v - np.floor(v)) * 2 - 1

    x, y, z = np.moveaxis(p, -1, 0)
    bed = face * (
        0.0038 * seed(3.6)
        + 0.007 * (f[..., 0] - 0.5) * seed(11.2)
        + 0.007 * (f[..., 1] - 0.5) * seed(17.9)
    )
    d = np.clip(h * 0.0125, -0.0115, 0.005) + bed * 0.72
    rug = sstep(np.maximum(abs(x) - 1.30, np.maximum(2.58 - z, z - 6.22)) / 0.16)
    sill = sstep(z / 0.30)
    return np.clip(d, -0.012, 0.006) * rug * sill


def selected(mat, n, p):
    x, y, z = p.mean(0)
    if mat == 15:
        return n[1] > 0.999 and abs(y - 0.005) < 0.001
    if -0.02 < z < 8.51 and abs(x) < 3.1:
        return (
            (abs(abs(x) - 2.94) < 0.001 and n[0] * x < -2.9)
            or (abs(z - 7.94) < 0.001 and n[2] < -0.999)
            or (abs(z) < 0.001 and n[2] > 0.999)
        )
    # Interior face only. The opposite faces, window returns and external buttresses remain untouched.
    return mat == 6 and (
        (abs(x - 30.5) < 0.001 and n[0] < -0.999 and -22.6 < z < -10.4)
        or (
            13.4 < x < 31.1
            and (
                (abs(z + 11) < 0.001 and n[2] < -0.999)
                or (abs(z + 22) < 0.001 and n[2] > 0.999)
            )
        )
    )


def coord_grid(low, high, mat, axis):
    base = {6: 0.029, 7: 0.020, 15: 0.0135}[mat]
    if axis != 1:
        return np.linspace(low, high, int(np.ceil((high - low) / base)) + 1)
    # Do not waste equally dense Nanite/fallback triangles near the seven-metre vault.
    y = [low]
    while y[-1] < high - 1e-7:
        y.append(min(high, y[-1] + base * (1 + 2.5 * sstep((y[-1] - 2.9) / 2.3))))
    if len(y) > 2 and (y[-1] - y[-2]) < base * 0.25:
        y.pop(-2)
    return np.asarray(y)


def adapt(x, y, height, mat):
    # Approximate the dense scan to a *metric* error. Spend triangles on a broken edge,
    # not on every square centimetre of a flat stone face. No runtime tessellation.
    xy = np.column_stack((x.ravel(), y.ravel()))
    z = height.ravel()
    ny, nx = x.shape
    iy = np.unique(np.r_[np.arange(0, ny, 9), ny - 1])
    ix = np.unique(np.r_[np.arange(0, nx, 9), nx - 1])
    chosen = np.zeros(len(z), bool)
    chosen[(iy[:, None] * nx + ix).ravel()] = True
    tol = 0.0011 if mat == 15 else 0.0018
    for it in range(20):
        ids = np.flatnonzero(chosen)
        mesh = Delaunay(xy[ids])
        f = mesh.find_simplex(xy, tol=1e-8)
        assert f.min() >= 0
        bf = np.einsum("nij,nj->ni", mesh.transform[f, :2], xy - mesh.transform[f, 2])
        bary = np.column_stack((bf, 1 - bf.sum(1)))
        pred = (z[ids[mesh.simplices[f]]] * bary).sum(1)
        err = np.abs(pred - z)
        bad = np.flatnonzero((err > tol) & ~chosen)
        if not len(bad):
            return ids, mesh.simplices.copy(), float(err.max())
        ranked = bad[np.argsort(-err[bad], kind="stable")]
        chosen[ranked[np.unique(f[ranked], return_index=True)[1]]] = True
    raise ValueError("Scan approximation failed to converge")


def quad(cols, ii, mat, n):
    ids = np.unique(ii.ravel())
    vs = cols["POSITION"][ids].astype(float)
    lo = vs.min(0)
    hi = vs.max(0)
    flat = int(np.argmax(abs(n)))
    a, b = [i for i in range(3) if i != flat]
    assert len({tuple(np.round(v, 5)) for v in vs}) == 4 and hi[flat] - lo[flat] < 1e-5

    def corner(i, j):
        return ids[
            np.argmin(
                abs(vs[:, a] - (hi if i else lo)[a])
                + abs(vs[:, b] - (hi if j else lo)[b])
            )
        ]

    ax = coord_grid(lo[a], hi[a], mat, a)
    bx = coord_grid(lo[b], hi[b], mat, b)
    x, y = np.meshgrid(ax, bx)
    u = (x - lo[a]) / (hi[a] - lo[a])
    v = (y - lo[b]) / (hi[b] - lo[b])
    o0, o1, o2, o3 = [corner(*ij) for ij in ((0, 0), (1, 0), (0, 1), (1, 1))]

    def interp(key):
        A = cols[key].astype(float, copy=False)
        U = u[..., None]
        V = v[..., None]
        return (1 - V) * ((1 - U) * A[o0] + U * A[o1]) + V * (
            (1 - U) * A[o2] + U * A[o3]
        )

    p = interp("POSITION")
    uv = interp("TEXCOORD_0")
    h = sample(fields[mat], texuv(uv, mat))
    wx, wy, wz = np.moveaxis(p, -1, 0)
    if mat == 15:
        height = fit_floor(p, uv, h)
    else:
        # True chipped bedding is centimetres deep; sawn faces stay broad. Restrict the
        # socket under the mounted candles, so fine relief never detaches the bracket.
        gate = abs(p[..., 0].mean()) < 4
        cap = 0.020 if gate else 0.029
        height = np.clip(
            h * (0.025 if mat == 7 else 0.035), -cap, 0.009 if gate else 0.013
        )
        if not gate and flat == 0:
            seat = sstep(
                (np.hypot((wz + 14.52) / 0.23, (wy - 2.10) / 0.37) - 0.65) / 0.68
            )
            height *= 0.13 + 0.87 * seat
    edge = np.minimum.reduce([x - lo[a], hi[a] - x, y - lo[b], hi[b] - y])
    height *= sstep(edge / (0.032 if mat == 15 else 0.050))
    p += height[..., None] * n
    # Supply only part of the macro slope to shading normals, because the retained scan normal
    # already contains it. The entire relief still contributes to visibility, silhouette and occlusion.
    dB, dA = np.gradient(p, bx, ax, axis=(0, 1))
    N = np.cross(dA, dB)
    N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-12)
    sgn = 1 if np.cross(np.eye(3)[a], np.eye(3)[b])[flat] * n[flat] > 0 else -1
    N *= sgn
    N = 0.32 * N + 0.68 * n
    N /= np.linalg.norm(N, axis=-1, keepdims=True)
    keep, faces, error = adapt(x, y, height, mat)
    faces = faces.astype(np.uint32)
    faces = faces[:, [0, 2, 1]] if sgn < 0 else faces
    geom = {
        "POSITION": p,
        "TEXCOORD_0": uv,
        "NORMAL": N,
        "COLOR_0": np.rint(interp("COLOR_0")),
    }
    assert set(geom) == set(cols)
    return (
        {
            k: a1.reshape(-1, a1.shape[-1])[keep].astype(cols[k].dtype)
            for k, a1 in geom.items()
        },
        faces,
        height,
        error,
    )


out = {
    "asset": {"version": "2.0", "generator": "AshenWatch scan-relief"},
    "scene": 0,
    "scenes": [{"nodes": [0]}],
    "nodes": [{"mesh": 0, "name": "AW_DepthSurface"}],
    "meshes": [{"name": "AW_DepthSurface", "primitives": []}],
    "materials": [],
    "bufferViews": [],
    "accessors": [],
}
binary = bytearray()
mats = {}
rects = []
totals = [0, 0]


def add(arr, kind, attr=False, normalized=False):
    a = np.ascontiguousarray(arr)
    binary.extend(b"\0" * (-len(binary) % 4))
    offset = len(binary)
    binary.extend(a.tobytes())
    view = len(out["bufferViews"])
    out["bufferViews"].append(
        {
            "buffer": 0,
            "byteOffset": offset,
            "byteLength": a.nbytes,
            "target": 34962 if attr else 34963,
        }
    )
    typ = {"uint8": 5121, "uint16": 5123, "uint32": 5125, "float32": 5126}[str(a.dtype)]
    acc = {
        "bufferView": view,
        "componentType": typ,
        "count": len(a),
        "type": "SCALAR" if a.ndim == 1 else "VEC" + str(a.shape[1]),
    }
    if normalized:
        acc["normalized"] = True
    if kind == "POSITION":
        acc.update(min=a.min(0).tolist(), max=a.max(0).tolist())
    out["accessors"].append(acc)
    return len(out["accessors"]) - 1


for pr in doc["meshes"][0]["primitives"]:
    mat = pr["material"]
    material = doc["materials"][mat]
    if material.get("alphaMode", "OPAQUE") != "OPAQUE":
        continue
    if mat not in mats:
        mats[mat] = len(out["materials"])
        out["materials"].append(placeholder_material(material))
    cols = {k: accessor(doc, blob, i) for k, i in pr["attributes"].items()}
    p = cols["POSITION"]
    tri = (
        (accessor(doc, blob, pr["indices"]) if "indices" in pr else np.arange(len(p)))
        .astype(np.uint32)
        .reshape(-1, 3)
    )
    totals[0] += len(tri)
    allcols = {k: [v] for k, v in cols.items()}
    i0 = len(p)
    remove = set()
    newidx = []
    groups = {}
    if mat in SCANS:
        for i, face in enumerate(tri):
            ps = p[face]
            n = np.cross(ps[1] - ps[0], ps[2] - ps[0])
            length = np.linalg.norm(n)
            if length < 1e-8:
                continue
            n /= length
            if selected(mat, n, ps):
                groups.setdefault(
                    tuple(np.round(np.r_[ps.min(0), ps.max(0), n], 4)), []
                ).append(i)
        for box, fi in groups.items():
            if len(fi) != 2:
                raise ValueError((mat, box, fi))
            n = np.array(box[-3:], dtype=float)
            arr, idx, height, error = quad(cols, tri[fi], mat, n)
            remove.update(fi)
            newidx.append(idx + i0)
            i0 += len(arr["POSITION"])
            for k in arr:
                allcols[k].append(arr[k])
            rects.append(
                dict(
                    material=int(mat),
                    bounds=[float(x) for x in box[:6]],
                    triangles=len(idx),
                    max_sampling_error_mm=round(error * 1000, 3),
                    range_mm=np.round(
                        1000 * np.array([height.min(), height.max()]), 2
                    ).tolist(),
                    percentiles_mm=np.round(
                        1000 * np.percentile(height, [5, 50, 95]), 2
                    ).tolist(),
                )
            )
    keep = np.ones(len(tri), bool)
    keep[list(remove)] = False
    ii = np.concatenate([tri[keep], *newidx])
    totals[1] += len(ii)
    attrs = {
        k: add(
            np.concatenate(v),
            k,
            True,
            doc["accessors"][pr["attributes"][k]].get("normalized", False),
        )
        for k, v in allcols.items()
    }
    out["meshes"][0]["primitives"].append(
        {
            "attributes": attrs,
            "indices": add(ii.ravel(), "index"),
            "material": mats[mat],
        }
    )
assert {r["material"] for r in rects} == set(SCANS) and sum(
    r["material"] == 15 for r in rects
) == 1
out["buffers"] = [{"byteLength": len(binary)}]
write_glb(OUT / "AW_DepthSurface.glb", out, bytes(binary))
report = {
    "source_sha256": hashlib.sha256(SOURCE.read_bytes()).hexdigest(),
    "uv_recipe": UV_INFO,
    "scan_checks": health,
    "rectangles": rects,
    "opaque_triangles_before_after": totals,
    "material_names": [m["name"] for m in out["materials"]],
}
(OUT / "mesh.json").write_text(json.dumps(report, indent=2) + "\n")
print("ASH_SCAN_RELIEF_BAKE", len(rects), totals)
