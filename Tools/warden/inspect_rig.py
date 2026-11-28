"""Measure supplied joint performances before assigning walk/run or stride phase; GLB metres, Y up."""

from pathlib import Path
import json, struct, sys
import numpy as np
from scipy.spatial.transform import Rotation
from PIL import Image, ImageDraw

p = Path(__file__).resolve().parents[2]
blob = (p / "SourceArt/characters/warden/VeiledWatchRig.glb").read_bytes()
n = struct.unpack_from("<I", blob, 12)[0]
g = json.loads(blob[20 : 20 + n])
buf = blob[28 + n :]
nodes = g["nodes"]
names = {v.get("name"): i for i, v in enumerate(nodes)}


def acc(i):
    a = g["accessors"][i]
    v = g["bufferViews"][a["bufferView"]]
    dim = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    return np.frombuffer(
        buf,
        dtype={5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[a["componentType"]],
        count=a["count"] * dim,
        offset=v.get("byteOffset", 0) + a.get("byteOffset", 0),
    ).reshape(-1, dim)


def poses(anim):
    cnt = len(acc(anim["samplers"][0]["input"]))
    t = np.tile([i.get("translation", [0, 0, 0]) for i in nodes], (cnt, 1, 1))
    q = np.tile([i.get("rotation", [0, 0, 0, 1]) for i in nodes], (cnt, 1, 1))
    for ch in anim["channels"]:
        k = ch["target"]
        sm = anim["samplers"][ch["sampler"]]
        a = acc(sm["output"])
        (t if k["path"] == "translation" else q)[:, k["node"]] = a
    m = np.tile(np.eye(4), (cnt, len(nodes), 1, 1))
    m[:, :, :3, :3] = (
        Rotation.from_quat(q.reshape(-1, 4)).as_matrix().reshape(cnt, -1, 3, 3)
    )
    m[:, :, :3, 3] = t

    def go(i):
        for j in nodes[i].get("children", []):
            m[:, j] = m[:, i] @ m[:, j]
            go(j)

    for i in g["scenes"][0]["nodes"]:
        go(i)
    return m


if __name__ == "__main__":
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    board = Image.new("RGB", (900, len(g["animations"]) * 130), "#202328")
    d = ImageDraw.Draw(board)
    dur = {}
    for row, a in enumerate(g["animations"]):
        m = poses(a)
        z = m[:, :, :3, 3]
        ix = lambda s: names[s]
        l = z[:, ix("LeftFoot")]
        r = z[:, ix("RightFoot")]
        hip = z[:, ix("Hips")]
        fj = ix("LeftToeBase")
        fr = (z[:, fj, 2] - l[:, 2]).mean()
        s = a["name"]
        p0 = int(np.argmax((l[:, 2] - r[:, 2]) * np.sign(fr)))
        per = len(l) - 1
        stride = float(np.ptp(l[:, 2] - r[:, 2]))
        v = np.diff(l[:, 2]) * 30 * np.sign(fr)
        close = np.linalg.norm(z[0] - z[-1], axis=1).max()
        dur[s] = dict(
            left_contact_fraction=p0 / per,
            frames=len(z),
            end_joint_error_m=float(close),
            toe_forward=float(fr),
            fore_aft_span=stride,
            hips_range=np.ptp(hip, axis=0).tolist(),
            left_ground_velocity_mps=float(
                -np.median(v[(l[:-1, 1] < np.quantile(l[:, 1], 0.35))])
            ),
            feet_y=[float(min(l[:, 1])), float(max(l[:, 1]))],
        )
        print(s, dur[s])
        d.text((4, row * 130 + 4), s, fill="white")
        for col, f in enumerate(np.linspace(0, per, 9, dtype=int)):
            v = z[f]
            origin = v[ix("Hips")]
            origin = origin.copy()
            origin[1] = 0
            for limb, color in [("Left", "#7fcfea"), ("Right", "#e4a963")]:
                for bones in (
                    [limb + "UpLeg", limb + "Leg", limb + "Foot", limb + "ToeBase"],
                    [limb + "Arm", limb + "ForeArm", limb + "Hand"],
                    ["Hips", "Spine2", "Head"],
                ):
                    xy = [
                        (
                            int(col * 95 + 75 + (v[ix(b), 2] - origin[2]) * 45),
                            int(row * 130 + 74 - (v[ix(b), 1]) * 49),
                        )
                        for b in bones
                    ]
                    d.line(xy, fill=color, width=3)
    board.save(out / "clip-inspection.jpg")
    (out / "source-motion.json").write_text(json.dumps(dur, indent=2) + "\n")
