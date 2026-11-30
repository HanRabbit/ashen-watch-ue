"""Clip only same-facing, coincident opaque triangles in the two fixed door surrounds.
Inputs: current UE LOD0 .faces files from AshSurfaceOwnership, in native centimetres.
Requires numpy and shapely >=2.1 (GEOS constrained Delaunay). No source triangle IDs hardcoded.
"""

import argparse, hashlib, json
from collections import defaultdict
from pathlib import Path
import numpy as np
from shapely import Polygon, STRtree, box, union_all, constrained_delaunay_triangles

FILES = [
    "Floors_OpaqueNanite",
    "Landmarks_OpaqueNanite",
    "Architecture_OpaqueNanite",
]  # keep threshold finish, then sculpted frame, then backing wall
REGIONS = {
    "gatehouse": ([-121, -76, 14], [121, 23, 305]),
    "chapel": ([1250, -1795, 43], [1378, -1505, 402]),
}
T = np.dtype([("id", "<i4"), ("slot", "<i4"), ("p", "<f4", (3, 3))])
EPS = 0.01  # cm²; never treat mere shared edges as overlap


def parts(geom):
    if geom.geom_type == "Polygon":
        return [geom] if not geom.is_empty else []
    return [p for g in getattr(geom, "geoms", ()) for p in parts(g)]


def run(folder, out):
    out.mkdir(parents=True, exist_ok=True)
    patches = defaultdict(dict)
    mats = {}
    sums = {}
    digests = {}
    for f in FILES:
        blob = (folder / (f + ".faces")).read_bytes()
        mats[f] = np.frombuffer(blob, T)
        digests[f] = hashlib.md5(blob).hexdigest()
    for region, (lo, hi) in REGIONS.items():
        groups = defaultdict(list)
        lo, hi = np.array(lo), np.array(hi)
        stats = dict(
            overlap_pairs=0,
            excess_area_cm2=0.0,
            coverage_error_cm2=0.0,
            source_faces_cut=0,
            new_triangles=0,
        )
        for priority, f in enumerate(FILES):
            records = mats[f]
            pts = records["p"]
            active = ((pts.max(1) >= lo) & (pts.min(1) <= hi)).all(1)
            for rec in records[active]:
                pts3 = rec["p"].astype(float)
                cross = np.cross(pts3[1] - pts3[0], pts3[2] - pts3[0])
                ax = int(np.argmax(abs(cross)))
                if abs(cross[ax]) < 0.02 or np.ptp(pts3[:, ax]) > 0.0008:
                    continue
                axes = [k for k in range(3) if k != ax]
                xy = pts3[:, axes]
                poly = Polygon(xy)
                clip = poly.intersection(box(*lo[axes], *hi[axes]))
                if clip.area < EPS:
                    continue
                key = (ax, round(pts3[:, ax].mean(), 2), int(np.sign(cross[ax])))
                groups[key].append(
                    (
                        priority,
                        int(rec["slot"]),
                        int(rec["id"]),
                        f,
                        xy,
                        poly,
                        clip,
                        pts3[:, ax].mean(),
                    )
                )
        for key, rows in groups.items():
            # Smaller source ID is a deterministic owner within the same slot. Only
            # subtract overlaps inside the ROI; keep both faces untouched beyond it.
            rows.sort(key=lambda r: r[:3])
            clips = [r[6] for r in rows]
            tree = STRtree(clips)
            kept = []
            touched = False
            for i, (_, slot, face, file, xy, poly, clip, h) in enumerate(rows):
                overlaps = []
                for j in tree.query(clip):
                    if j >= i or abs(rows[j][7] - h) > 0.001:
                        continue
                    overlap = clip.intersection(clips[j])
                    if overlap.area > EPS:
                        overlaps.append(overlap)
                        stats["overlap_pairs"] += 1
                if not overlaps:
                    kept.append(clip)
                    continue
                rem = poly.difference(union_all(overlaps))
                stats["excess_area_cm2"] += poly.area - rem.area
                axes = [k for k in range(3) if k != key[0]]
                regionpoly = box(*lo[axes], *hi[axes])
                encoded = []
                rebuilt = []
                for part in parts(rem):
                    for tri in constrained_delaunay_triangles(part).geoms:
                        if tri.area < 0.00001:
                            continue
                        q = np.array(tri.exterior.coords[:3])
                        v = np.linalg.solve((xy[1:] - xy[0]).T, (q - xy[0]).T).T
                        if np.linalg.det(v[1:] - v[0]) < 0:
                            v = v[[0, 2, 1]]
                        assert (v >= -1e-7).all() and (v.sum(1) <= 1 + 1e-7).all()
                        v = np.round(v, 11)
                        encoded.extend(v.flatten().tolist())
                        rebuilt.append(Polygon(xy[0] + v @ (xy[1:] - xy[0])))
                trimmed = union_all(rebuilt)
                assert trimmed.symmetric_difference(rem).area < 0.001, (
                    region,
                    file,
                    face,
                )
                assert not (
                    trimmed.difference(poly).area > 0.001
                    or poly.difference(regionpoly).difference(trimmed).area > 0.001
                )
                assert face not in patches[file]
                patches[file][face] = encoded
                kept.append(trimmed.intersection(regionpoly))
                touched = True
                stats["source_faces_cut"] += 1
                stats["new_triangles"] += len(encoded) // 6
            if touched:
                loss = union_all(clips).symmetric_difference(union_all(kept)).area
                assert loss < 0.001, (region, key, loss)
                stats["coverage_error_cm2"] += loss
        sums[region] = {
            k: round(float(v), 5) if isinstance(v, float) else v
            for k, v in stats.items()
        }
    for f in FILES:
        rows = [digests[f]] + [
            " ".join([str(idx)] + [f"{v:.11g}" for v in w])
            for idx, w in sorted(patches[f].items())
        ]
        (out / (f + ".patch")).write_text("\n".join(rows) + "\n")
    report = {
        "regions": sums,
        "changed_faces": {s: len(patches[s]) for s in FILES},
        "lod0_digest": digests,
    }
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return report


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("folder", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--expect-clean", action="store_true")
    a = ap.parse_args()
    r = run(a.folder, a.out)
    if a.expect_clean and any(r["changed_faces"].values()):
        raise SystemExit("remaining coincident render faces")
