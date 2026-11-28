#!/usr/bin/env python3
"""Create offline specs for a multi-piece, partially buried crag outcrop field."""
from __future__ import annotations

import json
import math
from pathlib import Path

import numpy as np

from crag_common import OUT_DIR, Terrain, combine_parts, load_keep_placement, load_mesh_parts, rotate_ue_xy, SOURCE_CRAG
from fit_ridge_crag import plateau_data

ROOT = OUT_DIR / "field"
ROOT.mkdir(parents=True, exist_ok=True)

# label, angle_deg, radius_m, scale, mode, height_value, yaw_deg
FIELDS = {
    "field-a": [
        ("top-a", 200.0, 10.0, 34.0, "drop", 0.3, 120.0),
        ("top-b", 245.0, 10.0, 30.0, "drop", 0.8, 180.0),
        ("top-c", 290.0, 9.0, 30.0, "drop", 1.2, 300.0),
        ("slope-d", 225.0, 24.0, 18.0, "rise", 4.0, 60.0),
        ("slope-e", 265.0, 23.0, 16.0, "rise", 5.0, 240.0),
        ("slope-f", 300.0, 26.0, 14.0, "rise", 3.0, 120.0),
    ],
    "field-b": [
        ("top-a", 190.0, 12.0, 36.0, "drop", 0.2, 120.0),
        ("top-b", 235.0, 12.0, 32.0, "drop", 0.6, 180.0),
        ("top-c", 280.0, 11.0, 30.0, "drop", 0.9, 300.0),
        ("slope-d", 220.0, 26.0, 20.0, "rise", 3.0, 60.0),
        ("slope-e", 260.0, 25.0, 18.0, "rise", 4.0, 240.0),
        ("slope-f", 300.0, 28.0, 16.0, "rise", 2.5, 120.0),
    ],
}


def main():
    keep = load_keep_placement()
    crag = combine_parts(load_mesh_parts(SOURCE_CRAG))
    plateau = plateau_data(crag)
    center = np.asarray(plateau["plateau_center_gltf_xz_m"], dtype=np.float64)
    seat = float(plateau["seat_reference_y_m"])
    anchor = np.asarray(keep["ue_anchor_cm"], dtype=np.float64)
    terrain = Terrain.from_scenery()
    base = anchor[2] / 100.0
    records = {}
    for field_name, specs in FIELDS.items():
        pieces = []
        for label, angle, radius, scale, mode, value, yaw in specs:
            a = math.radians(angle)
            x_m = anchor[0] / 100.0 + radius * math.cos(a)
            y_m = anchor[1] / 100.0 + radius * math.sin(a)
            if mode == "drop":
                top_m = base - value
                terrain_m = float(terrain.height_m(x_m, y_m))
            else:
                terrain_m = float(terrain.height_m(x_m, y_m))
                top_m = terrain_m + value
            center_rot = rotate_ue_xy(
                np.asarray([[center[0] * 100.0, center[1] * 100.0, 0.0]]), yaw
            )[0]
            loc = np.asarray(
                [
                    x_m * 100.0 - center_rot[0] * scale,
                    y_m * 100.0 - center_rot[1] * scale,
                    top_m * 100.0 - seat * 100.0 * scale,
                ]
            )
            pieces.append(
                {
                    "label": label,
                    "angle_deg": angle,
                    "radius_m": radius,
                    "scale": scale,
                    "mode": mode,
                    "height_value_m": value,
                    "yaw_deg": yaw,
                    "terrain_at_center_m": terrain_m,
                    "target_plateau_top_m": top_m,
                    "ue_component_location_cm": [float(v) for v in loc],
                }
            )
        records[field_name] = pieces
    (ROOT / "spec.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_FIELD_SPEC_OK", ROOT / "spec.json")


if __name__ == "__main__":
    main()
