"""Plan conservative LOD0 trims on the *active* render layers. No depth bias or UV edits.
Usage: python surface_ownership.py [export_folder] [--report report.json]
Requires numpy, shapely 2. Never compares different materials, layers or windings.
"""

import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import numpy as np
from shapely import polygons, union_all
from shapely.strtree import STRtree


def plan(path):
    data = path.read_bytes()
    digest = hashlib.md5(data).hexdigest()
    faces = np.frombuffer(
        data, dtype=[("id", "<i4"), ("slot", "<i4"), ("p", "<f4", (3, 3))]
    )
    p = faces["p"].astype("d")
    slot = faces["slot"]
    ids = faces["id"]
    n = len(ids)
    result = {"input_faces": n, "md5": digest, "exact": 0, "fully_covered": 0}
    remove = set()
    if "NonOpaque" not in path.stem:
        # Cyclic permutation preserves winding. Equality on exact exported float coordinates;
        # only canonicalize negative zero. Keep the lowest original id in each exact group.
        q = faces["p"].copy()
        q[q == 0] = 0.0
        bits = q.view("<u4")
        ranks = np.lexsort((bits[:, :, 2], bits[:, :, 1], bits[:, :, 0]), axis=1)[:, 0]
        canonical = q[np.arange(n)[:, None], (ranks[:, None] + np.arange(3)) % 3]
        key = np.empty((n, 10), dtype="<u4")
        key[:, 0] = slot
        key[:, 1:] = canonical.reshape(n, 9).view("<u4")
        keys = key.view("V40").ravel()
        _, first = np.unique(keys, return_index=True)
        dup = np.ones(n, dtype=bool)
        dup[first] = False
        remove.update(np.flatnonzero(dup).tolist())
        result["exact"] = len(remove)
        # Strict coplanar: every vertex shares the exact float axis coordinate. Need projected
        # positive area and equal normals; nearby surfaces, bevels and decals are not candidates.
        normals = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        buckets = defaultdict(list)
        for axis in range(3):
            flat = (
                (np.ptp(p[:, :, axis], axis=1) == 0)
                & (~dup)
                & (abs(normals[:, axis]) >= 40)
            )
            for i in np.flatnonzero(flat):
                buckets[
                    (
                        axis,
                        int(slot[i]),
                        float(p[i, 0, axis]),
                        bool(normals[i, axis] > 0),
                    )
                ].append(int(i))
        for (axis, _, __, ___), idx in buckets.items():
            if len(idx) < 2:
                continue
            ix = np.array(idx)
            areas = abs(normals[ix, axis]) * 0.5
            order = np.lexsort((ids[ix], -areas))
            ix = ix[order]
            areas = areas[order]
            axes = [a for a in range(3) if a != axis]
            poly = polygons(p[ix][:, :, axes])
            tree = STRtree(poly)
            kept = np.zeros(len(ix), bool)
            for j, t in enumerate(poly):
                candidates = tree.query(t)
                candidates = candidates[kept[candidates]]
                covers = False
                if len(candidates):
                    clips = [
                        poly[k]
                        for k in candidates
                        if poly[k].intersects(t) and not poly[k].touches(t)
                    ]
                    if clips:
                        covers = (
                            clips[0] if len(clips) == 1 else union_all(clips)
                        ).covers(t)
                if covers:
                    remove.add(int(ix[j]))
                    result["fully_covered"] += 1
                else:
                    kept[j] = True
        ordered = sorted(remove)
        result["by_slot"] = dict(sorted(Counter(int(slot[i]) for i in ordered).items()))
        result["examples_cm"] = [
            p[i].mean(axis=0).round(1).tolist()
            for i in ordered[:: max(1, len(ordered) // 8)][:8]
        ]
        assert all(int(np.sum(slot == s)) > c for s, c in result["by_slot"].items())
    result["removed"] = len(remove)
    result["remaining"] = n - len(remove)
    path.with_suffix(".trim").write_text(
        digest + "\n" + "".join(f"{ids[i]}\n" for i in sorted(remove))
    )
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "folder",
        type=Path,
        nargs="?",
        default=Path(__file__).resolve().parents[2] / "Saved/SurfaceOwnership",
    )
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = {}
    for path in sorted(args.folder.glob("*.faces")):
        report[path.stem] = plan(path)
        print(path.stem, report[path.stem], flush=True)
    assert len(report) == 7
    args.report.write_text(json.dumps(report, indent=2) + "\n")
