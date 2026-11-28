"""Correct only the lower robe's weights; leave the legs, torso and boots as rigged by Rodin."""

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components


def finish_hem(g, dst, acc):
    prim = g["meshes"][0]["primitives"][0]
    at = prim["attributes"]
    p = acc(at["POSITION"])
    tri = acc(prim["indices"]).reshape(-1, 3)
    # Below this cut the generated coat and trousers are distinct surface islands. Weld only for identification.
    xyz, inv = np.unique(np.round(p, 5), axis=0, return_inverse=True)
    inv = inv.ravel()
    cut = xyz[:, 1] < -0.40
    sub = inv[tri]
    sub = sub[cut[sub].all(axis=1)]
    edges = sub[:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2)
    graph = coo_matrix(
        (np.ones(len(edges)), edges.T), shape=(len(xyz), len(xyz))
    ).tocsr()
    ids = np.flatnonzero(cut)
    _, labs = connected_components(graph[ids][:, ids], directed=False)
    selected = np.zeros(len(xyz), bool)
    for group in np.unique(labs):
        subset = ids[labs == group]
        v = xyz[subset]
        if (
            len(v) > 1000
            and v[:, 1].min() > -0.70
            and v[:, 0].min() < -0.20
            and v[:, 0].max() > 0.20
        ):
            selected[subset] = True
    keep = selected[inv]
    assert 4000 < keep.sum() < 16000, (
        "Unexpected garment topology; do not repaint pants."
    )
    names = [g["nodes"][i]["name"] for i in g["skins"][0]["joints"]]
    j = np.column_stack([acc(at[f"JOINTS_{i}"]) for i in range(3)])
    w = np.column_stack([acc(at[f"WEIGHTS_{i}"]) for i in range(3)])
    old = np.zeros((len(p), len(names)), np.float32)
    np.add.at(old, (np.arange(len(p))[:, None], j), w)

    def smooth(x):
        x = np.clip(x, 0, 1)
        return x * x * (3 - 2 * x)

    left = smooth((p[:, 0] + 0.094) / 0.188)
    knee = smooth((-0.405 - p[:, 1]) / 0.105)
    blend = smooth((-0.40 - p[:, 1]) / 0.105) * keep
    fixed = old * (1 - blend[:, None])
    for side, amount in [("Left", left), ("Right", 1 - left)]:
        fixed[:, names.index(side + "Leg")] += blend * amount * knee
        fixed[:, names.index(side + "UpLeg")] += blend * amount * (1 - knee)
    sort = np.argsort(-fixed, axis=1)[:, :12]
    nw = np.take_along_axis(fixed, sort, axis=1)
    nw /= np.maximum(1e-12, nw.sum(axis=1, keepdims=True))
    j[keep] = sort[keep]
    w[keep] = nw[keep]
    for i in range(3):
        for name, data in [("JOINTS", j), ("WEIGHTS", w)]:
            a = g["accessors"][at[f"{name}_{i}"]]
            v = g["bufferViews"][a["bufferView"]]
            o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
            chunk = np.ascontiguousarray(data[:, i * 4 : i * 4 + 4]).tobytes()
            assert len(chunk) == v["byteLength"]
            dst[o : o + len(chunk)] = chunk
    print("Isolated lower robe:", int(keep.sum()), "vertices; legs/boots untouched.")
