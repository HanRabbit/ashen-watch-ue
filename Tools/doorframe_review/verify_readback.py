"""Verify a fresh UE export against the plan, ignoring only compacted triangle IDs."""

import argparse
import hashlib
import json
from collections import Counter
from pathlib import Path

import numpy as np
from plan import FILES, T


def key(row):
    # Slot, vertex order and float32 XYZ. Preserve multiplicity, including seams.
    return row.tobytes()[4:]


def verify(before, after, plan):
    report = {}
    for name in FILES:
        source = (before / (name + ".faces")).read_bytes()
        faces = np.frombuffer(source, T)
        lines = (plan / (name + ".patch")).read_text().splitlines()
        assert lines[0] == hashlib.md5(source).hexdigest()
        cuts = {
            int(v[0]): np.asarray(v[1:], dtype=float).reshape(-1, 3, 2)
            for v in (line.split() for line in lines[1:])
        }
        uncut = faces[~np.isin(faces["id"], list(cuts))]
        inventory = Counter(
            key(row) for row in np.fromfile(after / (name + ".faces"), T)
        )
        inventory.subtract(key(row) for row in uncut)
        assert all(
            v >= 0 for v in inventory.values()
        ), f"{name}: lost a triangle outside the plan"
        remaining = list(inventory.elements())
        triangles = np.frombuffer(b"".join(b"\x00" * 4 + k for k in remaining), T)
        available = np.ones(len(triangles), dtype=bool)
        worst = 0.0
        for face in faces[np.isin(faces["id"], list(cuts))]:
            p = face["p"].astype(float)
            for w in cuts[int(face["id"])]:
                expected = p[0] + w @ (p[1:] - p[0])
                candidates = np.flatnonzero(
                    available & (triangles["slot"] == face["slot"])
                )
                assert len(candidates), f"{name}: missing material or fragment"
                delta = np.abs(triangles["p"][candidates] - expected).max(axis=(1, 2))
                match = int(np.argmin(delta))
                assert (
                    delta[match] < 0.0002
                ), f"{name}: incorrect corner position or winding"
                worst = max(worst, float(delta[match]))
                available[candidates[match]] = False
        assert not available.any(), f"{name}: unexpected extra triangles"
        report[name] = dict(
            uncut_triangles_identical=len(uncut),
            replacement_triangles=len(triangles),
            max_corner_error_cm=round(worst, 8),
        )
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "after", "plan", "out"):
        parser.add_argument(arg, type=Path)
    a = parser.parse_args()
    r = verify(a.before, a.after, a.plan)
    a.out.write_text(json.dumps(r, indent=2) + "\n")
    print(a.out.read_text())
