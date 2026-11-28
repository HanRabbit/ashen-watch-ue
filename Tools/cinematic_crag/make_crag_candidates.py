#!/usr/bin/env python3
"""Write review transforms for a fixed set of crag yaw candidates."""
from __future__ import annotations

import json
from pathlib import Path

import numpy as np

from fit_ridge_crag import (
    CAMERAS,
    candidate_transform,
    camera_metrics,
    contact_profile,
    keep_support_polygon,
    plateau_data,
    prepare_geometry,
    scale_for_yaw,
)
from crag_common import OUT_DIR, foundation_surface_samples

YAWS = [0, 30, 60, 90, 120, 150, 180, 200, 215, 240, 270, 300, 330]
OUT = OUT_DIR / "candidates"
OUT.mkdir(parents=True, exist_ok=True)


def main():
    crag, keep, placement, terrain = prepare_geometry()
    plateau = plateau_data(crag)
    keep_poly = keep_support_polygon(placement)
    foundation = foundation_surface_samples(placement)
    keep_base = float(placement["ue_anchor_cm"][2])
    keep_stride = max(1, len(keep.positions) // 70000)
    records = []
    for yaw in YAWS:
        scale, support = scale_for_yaw(
            keep_poly,
            np.asarray(plateau["plateau_hull_gltf_xz_m"]),
            np.asarray(plateau["plateau_center_gltf_xz_m"]),
            float(yaw),
            float(placement["ue_scale"]),
        )
        tr = candidate_transform(crag, keep, placement, plateau, float(yaw), scale)
        crag_world = tr["crag_world_vertices_cm"]
        below = crag_world[crag_world[:, 2] <= keep_base + 50.0]
        kw = tr["keep_world_vertices_cm"][::keep_stride]
        kn = tr["keep_world_normals"][::keep_stride]
        metrics = {name: camera_metrics(cam, crag_world, below, kw, kn, keep_base, foundation) for name, cam in CAMERAS.items()}
        contact = contact_profile(crag_world, terrain, np.asarray(placement["ue_anchor_cm"]))
        rec = {
            "yaw_deg": yaw,
            "scale": scale,
            "location": tr["ue_component_location_cm"],
            "metrics": metrics,
            "contact": contact,
            "support": support,
        }
        path = OUT / f"yaw-{yaw:03d}.json"
        path.write_text(json.dumps(rec, indent=2) + "\n")
        records.append(rec)
    (OUT / "index.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_CANDIDATES_OK", len(records), OUT)


if __name__ == "__main__":
    main()
