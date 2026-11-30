"""Recover the credited casting, retaining its UVs, normals, tangents and authored PBR maps."""

from pathlib import Path
import json, struct, sys
import cv2
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "Saved/WatchFittings/art"
OUT.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(ROOT / "Tools/cinematic_chapel_daylight"))
from inspect_chapel_windows import read_glb, accessor


def build():
    doc, data = read_glb(ROOT / "SourceArt/watch_fittings/OldBronzeBell.glb")
    src = doc["meshes"][2]["primitives"][0]
    mat = doc["materials"][src["material"]]
    assert mat["name"] == "Bell"
    buf = bytearray()
    views = []
    arrays = []

    def pack(ident, pos=False):
        arr = accessor(doc, data, ident).copy()
        a = doc["accessors"][ident].copy()
        if pos:
            mn, mx = arr.min(0), arr.max(0)
            arr -= ((mn[0] + mx[0]) / 2, mx[1], (mn[2] + mx[2]) / 2)
            arr *= 0.63 / (mx[1] - mn[1])
            arr[:, 1] -= 0.165
            a.update(min=arr.min(0).tolist(), max=arr.max(0).tolist())
        buf.extend(b"\0" * (-len(buf) % 4))
        views.append(dict(buffer=0, byteOffset=len(buf), byteLength=arr.nbytes))
        buf.extend(arr.tobytes())
        a.pop("byteOffset", None)
        a["bufferView"] = len(views) - 1
        arrays.append(a)
        return len(arrays) - 1

    attr = {
        k: pack(v, k == "POSITION")
        for k, v in src["attributes"].items()
        if k != "TEXCOORD_1"
    }
    prim = {"attributes": attr, "indices": pack(src["indices"])}
    name = "SM_AW_SextonCasting"
    model = dict(
        asset=dict(version="2.0", extras=doc["asset"]["extras"]),
        scene=0,
        scenes=[dict(nodes=[0])],
        nodes=[dict(mesh=0, name=name)],
        meshes=[dict(name=name, primitives=[prim])],
        buffers=[dict(byteLength=len(buf))],
        bufferViews=views,
        accessors=arrays,
    )
    j = json.dumps(model).encode()
    j += b" " * (-len(j) % 4)
    buf.extend(b"\0" * (-len(buf) % 4))
    (OUT / (name + ".glb")).write_bytes(
        struct.pack("<4s4I", b"glTF", 2, 28 + len(j) + len(buf), len(j), 0x4E4F534A)
        + j
        + struct.pack("<II", len(buf), 0x004E4942)
        + buf
    )
    for role, slot in [
        ("Color", mat["pbrMetallicRoughness"]["baseColorTexture"]),
        ("Normal", mat["normalTexture"]),
        ("ORM", mat["pbrMetallicRoughness"]["metallicRoughnessTexture"]),
    ]:
        img = doc["textures"][slot["index"]]["extensions"]["EXT_texture_webp"]["source"]
        view = doc["bufferViews"][doc["images"][img]["bufferView"]]
        raw = data[view["byteOffset"] : view["byteOffset"] + view["byteLength"]]
        pixels = cv2.imdecode(np.frombuffer(raw, np.uint8), cv2.IMREAD_COLOR)
        assert pixels is not None
        if role == "Normal":
            pixels[:, :, 1] = (
                255 - pixels[:, :, 1]
            )  # glTF OpenGL Y+ -> UE tangent normal Y-
        if (
            role == "Color"
        ):  # Bring green oxidation into the warm soot palette without flattening the authored variation.
            grey = cv2.cvtColor(pixels, cv2.COLOR_BGR2GRAY)[..., None]
            pixels = np.uint8(
                np.clip(
                    (0.63 * pixels + 0.37 * grey) * np.array([0.82, 0.88, 1.05]), 0, 255
                )
            )
        if role == "ORM":
            pixels[:, :, 1] = np.maximum(
                pixels[:, :, 1], 116
            )  # worn, not polished; do not alter authored metal distribution
        assert cv2.imwrite(str(OUT / ("T_AW_Casting_" + role + ".png")), pixels)


def stop_profiles():
    # Trace the board envelope rather than invent a second arch radius. Output in local cm.
    from shapely.geometry import MultiPoint, LineString

    sys.path.insert(0, str(ROOT / "Tools/threshold_craft"))
    import check_door_swing as c

    doors = c.meshes(c.SOURCE / "doors/Doors.glb")
    fits, _ = c.native_fit()
    profiles = {}
    for name, leaves in [
        ("Gate", ["gatehouse"]),
        ("Chapel", ["chapelFrontL", "chapelFrontR"]),
    ]:
        pts = []
        gate = name == "Gate"
        for leaf in leaves:
            _, yaw, _, pos, scale, _ = fits[leaf]
            p = c.transform(doors["SM_AW_Door_" + leaf], pos, yaw, scale).reshape(-1, 3)
            pts.extend(
                zip(p[:, 0] if gate else p[:, 1] + 1650, p[:, 2] - (0 if gate else 45))
            )
        poly = MultiPoint(pts).convex_hull
        x0, _, x1, _ = poly.bounds
        half = min(abs(x0), x1) - 1.4
        boxes = []
        for u in np.linspace(-half, half, 31):
            h = poly.intersection(LineString([(u, -5), (u, 500)])).bounds[3]
            boxes.append([round(u, 3), round(h - 1.2, 3)])
        profiles[name] = [[-half, 0], *boxes, [half, 0]]
    (OUT / "stops.json").write_text(json.dumps(profiles))


def sheet_iron():
    # Single unwrap of the folded sheet. Localised hammer depressions, lap seam,
    # and rain runs from the three rivets, instead of tiling noise over the prop.
    n = 768
    y, x = np.mgrid[:n, :n] / float(n)
    rng = np.random.default_rng(147)

    def grain(scale):
        tex = rng.normal(0, 1, (scale, scale)).astype("float32")
        return cv2.resize(tex, (n, n), interpolation=cv2.INTER_CUBIC)

    # v=0 shoulder, v=1 rolled lip. Periodic distance across the rear UV seam.
    h = np.zeros((n, n))
    ox = np.zeros_like(h)
    for _ in range(62):
        u, v = rng.random(2)
        du = np.minimum(abs(x - u), 1 - abs(x - u))
        g = np.exp(
            -(
                (du / rng.uniform(0.015, 0.053)) ** 2
                + ((y - v) / rng.uniform(0.035, 0.115)) ** 2
            )
            * 2
        )
        h -= rng.uniform(0.12, 0.63) * g
    for v in (0.32, 0.55, 0.81):
        run = np.maximum(0, y - v)
        ox += (
            np.exp(
                -(((x - (0.33 + 0.003 * np.sin(run * 13))) / (0.005 + run * 0.01)) ** 2)
            )
            * np.exp(-run * 9)
            * (y >= v)
        )
    coarse = grain(12)
    fine = grain(340)
    h += 0.025 * grain(85) + 0.012 * fine
    lip = np.clip((y - 0.92) / 0.08, 0, 1)
    base = (
        np.array([61.0, 65.0, 68.0])
        + np.clip(coarse, -2, 2)[:, :, None] * 5.9
        + (h * 10 + fine * 2 + lip * 17)[:, :, None]
    )
    rust = np.clip(0.34 * ox + 0.18 * np.maximum(0, coarse - 0.3), 0, 0.66)[:, :, None]
    base = base * (1 - rust) + np.array([48, 69, 99]) * rust
    dy, dx = np.gradient(h)
    norm = np.stack((-dx * 11, dy * 18, np.ones_like(h)), 2)
    norm /= np.linalg.norm(norm, axis=2, keepdims=True)
    rough = np.clip(173 + 19 * coarse + 47 * rust[:, :, 0] - 35 * lip, 95, 237)
    metal = np.clip(139 - 120 * rust[:, :, 0] + 47 * lip, 38, 209)
    packed = np.stack((metal, rough, np.full_like(h, 255)), 2)
    for role, img in [
        ("Color", base),
        ("Normal", (norm[:, :, ::-1] * 0.5 + 0.5) * 255),
        ("ORM", packed),
    ]:
        assert cv2.imwrite(
            str(OUT / ("T_AW_Sheet_" + role + ".png")), np.uint8(np.clip(img, 0, 255))
        )


if __name__ == "__main__":
    build()
    stop_profiles()
    sheet_iron()
