"""Seat rigid leaf cards and tuft roots on the authored court. Offline, glTF metres/Y up.
No changes to the source snapshot, UVs, transforms of wall ivy, or simulation heights.
"""

import json
import math
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools/cinematic_chapel_daylight"))
from inspect_chapel_windows import accessor, read_glb


def support_mesh():
    sections = []
    for name in ("three/architecture", "three/floors", "ash-yard/AshYardDetails"):
        doc, data = read_glb(ROOT / "SourceArt" / f"{name}.glb")
        for mesh in doc["meshes"]:
            for p in mesh["primitives"]:
                verts = accessor(doc, data, p["attributes"]["POSITION"])
                ids = (
                    accessor(doc, data, p["indices"])
                    if "indices" in p
                    else np.arange(len(verts))
                )
                tri = verts[ids.reshape(-1, 3)].astype(float)
                # Reject walls, undersides, furniture, upper galleries and cellar floors.
                normal = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
                y = tri[:, :, 1]
                keep = (
                    (normal[:, 1] > 0.68 * np.linalg.norm(normal, axis=1))
                    & (y.min(1) > -0.16)
                    & (y.max(1) < 0.12)
                )
                sections.extend(tri[keep])
    triangles = np.asarray(sections)
    bins = defaultdict(list)
    for i, tri in enumerate(triangles):
        lo = np.floor(tri.min(0)).astype(int)
        hi = np.floor(tri.max(0)).astype(int)
        for x in range(lo[0], hi[0] + 1):
            for z in range(lo[2], hi[2] + 1):
                bins[x, z].append(i)
    cells = {k: triangles[ids] for k, ids in bins.items()}

    def height(x, z):
        tri = cells.get((math.floor(x), math.floor(z)))
        if tri is None:
            return None
        a = tri[:, 0]
        u = tri[:, 1] - a
        v = tri[:, 2] - a
        det = u[:, 0] * v[:, 2] - u[:, 2] * v[:, 0]
        dx = x - a[:, 0]
        dz = z - a[:, 2]
        s = (dx * v[:, 2] - dz * v[:, 0]) / det
        t = (u[:, 0] * dz - u[:, 2] * dx) / det
        hit = (s >= -1e-7) & (t >= -1e-7) & (s + t <= 1 + 1e-7)
        return (
            float(np.max((a[:, 1] + s * u[:, 1] + t * v[:, 1])[hit]))
            if hit.any()
            else None
        )

    return height


def main():
    height = support_mesh()
    src = ROOT / "SourceArt/three/instances"
    doc, data = read_glb(src / "CourtyardScatter.glb")
    prototypes = {
        node["name"][3:]: accessor(
            doc,
            data,
            doc["meshes"][node["mesh"]]["primitives"][0]["attributes"]["POSITION"],
        )
        for node in doc["nodes"]
    }
    offsets = {}
    gaps = {}
    for group in json.loads((src / "instances.json").read_text())["groups"]:
        key = group["key"]
        if group["kind"] == "Ivy":
            continue
        local = np.unique(prototypes[key], axis=0)
        if group["kind"] == "Grass":
            local = local[local[:, 1] < local[:, 1].min() + 0.003]
        rows = []
        before = []
        for row in group["instances"]:
            m = np.array(row[:16]).reshape(4, 4)
            pts = local @ m[:3, :3] + m[3, :3]
            hits = [(y - h) for x, y, z in pts if (h := height(x, z)) is not None]
            # A curled leaf rests at its first point of contact; a tuft is planted
            # until all basal stems meet soil. Missing support = leave authored placement.
            gap = (
                (min(hits) if group["kind"] == "Litter" else max(hits))
                if len(hits) == len(pts)
                else None
            )
            if gap is None or abs(gap) > 0.12:
                rows.append(None)
                continue
            offset = (0.0007 if group["kind"] == "Litter" else -0.0015) - gap
            before.append(gap * 100)
            rows.append(round(offset * 100, 4))
        offsets[key] = rows
        gaps[key] = before
    out = ROOT / "Saved/ContactReview"
    out.mkdir(parents=True, exist_ok=True)
    summary = {
        k: {
            "grounded": len(g),
            "total": len(offsets[k]),
            "original_gap_cm_min_max": [round(min(g), 3), round(max(g), 3)],
        }
        for k, g in gaps.items()
    }
    (out / "scatter-offsets.json").write_text(json.dumps(offsets))
    print(json.dumps(summary, indent=2))
    return summary


if __name__ == "__main__":
    main()
