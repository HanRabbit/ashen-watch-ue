"""Check data rather than a beauty frame: unchanged topology outside the cut and correct UV/height inside."""

import hashlib, json, sys
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools/cinematic_chapel_daylight"))
from inspect_chapel_windows import read_glb, accessor

S = ROOT / "SourceArt/surface_depth"
O = ROOT / "Saved/SurfaceDepth"


def check():
    raw, rbuf = read_glb(ROOT / "SourceArt/three/architecture.glb")
    cut, cbuf = read_glb(O / "AW_DepthSurface.glb")
    m = json.loads((O / "mesh.json").read_text())
    src = [
        p
        for p in raw["meshes"][0]["primitives"]
        if raw["materials"][p["material"]].get("alphaMode", "OPAQUE") == "OPAQUE"
    ]
    patches = m["rectangles"]
    records = {}
    floor = {}
    untouched = 0
    for name, data in json.loads((S / "scans.json").read_text()).items():
        assert (
            hashlib.sha256((S / (name + "_height.png")).read_bytes()).hexdigest()
            == data["sha256"]
        )
    assert len(src) == len(cut["meshes"][0]["primitives"])
    for a, b in zip(src, cut["meshes"][0]["primitives"]):
        mat = a["material"]
        name = raw["materials"][mat]["name"]
        assert cut["materials"][b["material"]]["name"] == name and set(
            a["attributes"]
        ) == set(b["attributes"])
        ac = {k: accessor(raw, rbuf, i) for k, i in a["attributes"].items()}
        bc = {k: accessor(cut, cbuf, i) for k, i in b["attributes"].items()}
        start = len(ac["POSITION"])
        assert all(np.array_equal(v, bc[k][:start]) for k, v in ac.items())
        ia = (
            accessor(raw, rbuf, a["indices"]) if "indices" in a else np.arange(start)
        ).reshape(-1, 3)
        ib = accessor(cut, cbuf, b["indices"]).reshape(-1, 3)
        extra = (ib >= start).all(axis=1)
        assert ((ib < start).all(axis=1) | extra).all()
        if mat not in (6, 7, 15):
            assert np.array_equal(ia, ib)
            untouched += len(ia)
            continue
        old = {tuple(i) for i in ia.tolist()}
        kept = {tuple(i) for i in ib[~extra].tolist()}
        assert kept <= old
        missing = np.asarray(list(old - kept))
        boxes = [
            tuple(np.round(r["bounds"], 4)) for r in patches if r["material"] == mat
        ]
        rem = ac["POSITION"][missing].astype(float)
        actual = np.round(np.c_[rem.min(1), rem.max(1)], 4)
        assert sorted(map(tuple, actual)) == sorted(boxes * 2)
        ids = ib[extra]
        p = bc["POSITION"][ids]
        uv = bc["TEXCOORD_0"][ids]
        N = bc["NORMAL"][ids].mean(1)
        winding = (np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]) * N).sum(1)
        jac = abs(
            np.linalg.det(np.stack((uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]), axis=-1))
        )
        assert winding.min() > 0 and jac.min() > 1e-10
        records[name] = {
            "replaced_triangles": len(missing),
            "new_triangles": len(ids),
            "min_signed_double_area_m2": float(winding.min()),
            "min_abs_uv_jacobian": float(jac.min()),
        }
        untouched += len(ia) - len(missing)
        if mat == 15:
            v = bc["POSITION"][start:]
            x, y, z = v.T
            uv = bc["TEXCOORD_0"][start:]
            height = y - 0.005
            assert np.allclose(uv, np.c_[(x + 3.5) / 2, (8.5 - z) / 2], atol=2e-6)
            protected = ((abs(x) < 1.30) & (z > 2.58) & (z < 6.22)) | (abs(z) < 0.0001)
            assert np.max(abs(height[protected])) < 1e-6
            assert -0.013 < height.min() < -0.008 and 0.002 < height.max() < 0.007
            floor = {
                "relief_min_max_mm": (
                    np.round(1000 * np.array([height.min(), height.max()]), 2)
                ).tolist(),
                "max_under_rug_and_sill_mm": round(
                    float(np.max(abs(height[protected])) * 1000), 4
                ),
                "uv0_native_2m_repeat": True,
            }
    # Check actual vertex samples, not just nominal material bounds. Boots and veil opening must stay put.
    outfit = ROOT / "SourceArt/characters/warden"
    j, b = read_glb(outfit / "VeiledWatchRig.glb")
    a = j["meshes"][0]["primitives"][0]["attributes"]
    p = accessor(j, b, a["POSITION"])
    uv = accessor(j, b, a["TEXCOORD_0"])
    im = np.asarray(Image.open(outfit / "textile/T_WardenTailoring.png"))
    ix = (uv * np.array([im.shape[1], im.shape[0]])).astype(int)
    val = (
        (im[ix[:, 1] % im.shape[0], ix[:, 0] % im.shape[1], 1].astype(float) - 128)
        * 6
        / 127
    )
    assert (
        abs(val[p[:, 1] < -0.78]).max() < 0.1
        and np.max(abs(val)) <= 6
        and (abs(val) > 0.5).sum() > 1000
    )
    return dict(
        unchanged_opaque_triangles=untouched,
        mesh_checks=records,
        floor=floor,
        wardrobe_mm={
            "sampled_range": np.round([val.min(), val.max()], 2).tolist(),
            "boot_max": float(abs(val[p[:, 1] < -0.78]).max()),
        },
    )


if __name__ == "__main__":
    print(json.dumps(check(), indent=2))
