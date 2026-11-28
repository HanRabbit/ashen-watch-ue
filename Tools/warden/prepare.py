"""Cut and phase-align full-body authored cycles; never generate synthetic limb motion."""

import copy
from inspect_rig import acc, buf, g, json, names, np, p, poses, struct
from hem import finish_hem

out = p / "Saved/WardenImport"
out.mkdir(exist_ok=True)
auth = g["animations"]
dst = bytearray(buf)
src = {a["name"]: a for a in auth}
from finish_veil import finish

finish(g, buf, dst, acc)
finish_hem(g, dst, acc)


def push(a, typ):
    a = np.ascontiguousarray(a, dtype="<f4")
    start = len(dst)
    dst.extend(a.tobytes())
    view = len(g["bufferViews"])
    g["bufferViews"].append({"buffer": 0, "byteOffset": start, "byteLength": a.nbytes})
    index = len(g["accessors"])
    g["accessors"].append(
        {
            "bufferView": view,
            "componentType": 5126,
            "count": len(a),
            "type": typ,
            "min": np.atleast_1d(a.min(axis=0)).tolist(),
            "max": np.atleast_1d(a.max(axis=0)).tolist(),
        }
    )
    return index


clips = [copy.deepcopy(src["human_000093"])]
clips[0]["name"] = "Idle"
for name, key, period in [("Walk", "human_000089", 31), ("Run", "human_000049", 19)]:
    z = poses(src[key])[:period, :, :3, 3]
    l = z[:, names["LeftFoot"], 2]
    r = z[:, names["RightFoot"], 2]
    forward = np.sign(np.mean(z[:, names["LeftToeBase"], 2] - l))
    start = int(np.argmax((l - r) * forward))
    print(name, "left lead sample", start, "of", period)
    a = copy.deepcopy(src[key])
    a["name"] = name
    t = push(np.arange(period + 1) / 30, "SCALAR")
    ids = (np.arange(period + 1) + start) % period
    for sm in a["samplers"]:
        orig = sm["output"]
        values = acc(orig)[ids].copy()
        typ = g["accessors"][orig]["type"]
        if typ == "VEC4":
            for i in range(1, len(values)):
                if np.dot(values[i], values[i - 1]) < 0:
                    values[i] *= -1
        sm["input"] = t
        sm["output"] = push(values, typ)
    clips.append(a)
g["animations"] = clips
g["buffers"][0]["byteLength"] = len(dst)
js = json.dumps(g, separators=(",", ":")).encode()
js += b" " * (-len(js) % 4)
dst += b"\0" * (-len(dst) % 4)
(out / "AW_VeiledWarden.glb").write_bytes(
    struct.pack("<4sIIII", b"glTF", 2, 28 + len(js) + len(dst), len(js), 0x4E4F534A)
    + js
    + struct.pack("<II", len(dst), 0x004E4942)
    + dst
)
