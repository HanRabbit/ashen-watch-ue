"""Finish the *inside* of the hood in bind space. Preserve the generated hood, rim and all skin weights.
The raw mesh has no facial features; its smooth, partly metallic insert reads as moulded rubber in a key light.
Give this one panel shallow bias folds and bake a matte woven response to the existing unique atlas.
"""

import io
import numpy as np
from PIL import Image


def finish(g, source, dest, accessor):
    prim = g["meshes"][0]["primitives"][0]
    attr = prim["attributes"]
    point = accessor(attr["POSITION"]).copy()
    tri = accessor(prim["indices"]).reshape(-1, 3)
    uv = accessor(attr["TEXCOORD_0"])
    ims = {}
    for im in g["images"]:
        v = g["bufferViews"][im["bufferView"]]
        i = v.get("byteOffset", 0)
        ims[im["name"]] = np.array(
            Image.open(io.BytesIO(source[i : i + v["byteLength"]])).convert("RGB")
        )
    diffuse = ims["texture_diffuse"]
    orm = ims["texture_metallic-texture_roughness"]
    h, w = diffuse.shape[:2]

    def ramp(a, b, t):
        u = np.clip((t - a) / (b - a), 0, 1)
        return u * u * (3 - 2 * u)

    def bias(x, y):
        return (
            2
            * np.pi
            * ((y - 0.61 - 0.23 * x + 0.89 * x * x + 0.004 * np.sin(42 * x)) / 0.056)
        )

    def region(x, y, z):
        return (
            (1 - ramp(0.070, 0.108, abs(x)))
            * ramp(0.585, 0.62, y)
            * (1 - ramp(0.793, 0.84, y))
            * ramp(0.00, 0.044, z)
            * (1 - ramp(0.125, 0.16, z))
        )

    def dye(c, m):
        return (1 - ramp(62, 86, c[..., 0].astype(float))) * ramp(
            19, 45, m[..., 2].astype(float)
        )

    x, y, z = point.T
    ix = np.clip((uv[:, 0] * w).astype(int), 0, w - 1)
    iy = np.clip((uv[:, 1] * h).astype(int), 0, h - 1)
    mask = region(x, y, z) * dye(diffuse[iy, ix], orm[iy, ix])
    f = bias(x, y)
    old = point.copy()
    point[:, 2] += mask * (0.0038 * np.sin(f) + 0.0009 * np.sin(2 * f + 0.8))

    def overwrite(i, array):
        a = g["accessors"][i]
        view = g["bufferViews"][a["bufferView"]]
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        data = np.ascontiguousarray(array, dtype="<f4").tobytes()
        dest[start : start + len(data)] = data

    overwrite(attr["POSITION"], point)

    # Rotate the imported shading normals by the geometric change rather than smoothing UV / cuff seams.
    def normals(pos):
        v = pos[tri]
        n = np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0])
        s = np.zeros_like(pos)
        for k in range(3):
            np.add.at(s, tri[:, k], n)
        return s / np.maximum(np.linalg.norm(s, axis=1, keepdims=True), 1e-12)

    n0 = accessor(attr["NORMAL"]).copy()
    n0 += normals(point) - normals(old)
    n0 /= np.maximum(np.linalg.norm(n0, axis=1, keepdims=True), 1e-12)
    overwrite(attr["NORMAL"], n0)
    # Barycentric atlas rasterization in metric space: a panel's folds and yarn continue across UV seams.
    covered = np.zeros((h, w), np.float32)
    for ids in tri[np.any(mask[tri] > 0.001, axis=1)]:
        verts = uv[ids] * [w, h] - 0.5
        (x0, y0), (x1, y1), (x2, y2) = verts
        a, b = np.maximum(np.floor(verts.min(axis=0)).astype(int), 0)
        c, d = np.minimum(np.ceil(verts.max(axis=0)).astype(int), [w - 1, h - 1])
        xx, yy = np.meshgrid(np.arange(a, c + 1), np.arange(b, d + 1))
        det = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(det) < 1e-6:
            continue
        l = ((y1 - y2) * (xx - x2) + (x2 - x1) * (yy - y2)) / det
        m = ((y2 - y0) * (xx - x2) + (x0 - x2) * (yy - y2)) / det
        k = 1 - l - m
        t = (l >= 0) & (m >= 0) & (k >= 0)
        X = xx[t]
        Y = yy[t]
        p = np.stack((l[t], m[t], k[t]), axis=1) @ old[ids]
        x, y, z = p.T
        al = (region(x, y, z) * dye(diffuse[Y, X], orm[Y, X]))[:, None]
        active = al[:, 0] > 0.005
        if not active.any():
            continue
        yarn = np.sin(2 * np.pi * (x * 216 + y * 46)) * np.sin(
            2 * np.pi * (y * 188 - x * 33)
        )
        shade = 2.7 * np.sin(bias(x, y) - 0.76) + 1.85 * yarn
        target = np.array([26, 25, 26]) + shade[:, None]
        diffuse[Y, X] = np.rint(diffuse[Y, X] * (1 - al) + target * al).astype("uint8")
        orm[Y, X, 1:] = np.rint(
            orm[Y, X, 1:] * (1 - al) + np.array([246, 0]) * al
        ).astype("uint8")
        covered[Y[active], X[active]] = al[active, 0]
    print(
        "Veil: vertices",
        np.count_nonzero(mask > 0.01),
        "atlas texels",
        np.count_nonzero(covered),
    )
    assert np.count_nonzero(covered) > 1000 and np.count_nonzero(mask > 0.01) > 80
    from umber import dye_umber

    dye_umber(diffuse, orm, covered)
    for im in g["images"]:
        if im["name"] not in ("texture_diffuse", "texture_metallic-texture_roughness"):
            continue
        stream = io.BytesIO()
        Image.fromarray(ims[im["name"]]).save(stream, format="PNG")
        data = stream.getvalue()
        dest.extend(b"\0" * (-len(dest) % 4))
        offset = len(dest)
        dest.extend(data)
        g["bufferViews"][im["bufferView"]] = {
            "buffer": 0,
            "byteOffset": offset,
            "byteLength": len(data),
        }
    dest.extend(b"\0" * (-len(dest) % 4))
