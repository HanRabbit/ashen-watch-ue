#!/usr/bin/env python3
"""Create outboard buttress-ring specs: crag pieces sit on the foundation rim,
not under the keep, and break the smooth terrain slope."""
from __future__ import annotations

import json
import math
from pathlib import Path

import numpy as np

from crag_common import OUT_DIR, Terrain, combine_parts, load_keep_placement, load_mesh_parts, rotate_ue_xy, SOURCE_CRAG
from fit_ridge_crag import plateau_data

ROOT = OUT_DIR / "buttress"
ROOT.mkdir(parents=True, exist_ok=True)

# label, angle_deg, radius_m, scale, mode, value, yaw_deg
SPECS = {
    "buttress-a": [
        ("rim-a", 200.0, 22.0, 36.0, "drop", 0.5, 120.0),
        ("rim-b", 235.0, 24.0, 34.0, "drop", 0.8, 180.0),
        ("rim-c", 270.0, 25.0, 32.0, "drop", 1.0, 240.0),
        ("rim-d", 300.0, 24.0, 30.0, "drop", 1.2, 300.0),
        ("slope-e", 220.0, 34.0, 18.0, "rise", 6.0, 60.0),
        ("slope-f", 280.0, 34.0, 16.0, "rise", 5.0, 240.0),
    ],
    "buttress-c": [
        ("rim-a", 205.0, 23.0, 38.0, "drop", 0.2, 150.0),
        ("rim-b", 240.0, 25.0, 36.0, "drop", 1.2, 210.0),
        ("rim-c", 275.0, 26.0, 34.0, "drop", 2.2, 270.0),
        ("rim-d", 305.0, 26.0, 32.0, "drop", 3.2, 330.0),
        ("slope-e", 225.0, 34.0, 20.0, "rise", 7.0, 60.0),
        ("slope-f", 280.0, 36.0, 18.0, "rise", 6.0, 240.0),
        ("slope-g", 320.0, 36.0, 16.0, "rise", 5.0, 300.0),
    ],
    "buttress-d": [
        ("rim-a", 200.0, 22.0, 40.0, "drop", 0.4, 120.0),
        ("rim-b", 238.0, 24.0, 38.0, "drop", 0.8, 180.0),
        ("rim-c", 272.0, 25.0, 36.0, "drop", 1.6, 240.0),
        ("rim-d", 306.0, 26.0, 34.0, "drop", 2.4, 300.0),
        ("slope-e", 222.0, 33.0, 22.0, "rise", 6.0, 60.0),
        ("slope-f", 278.0, 35.0, 20.0, "rise", 5.0, 240.0),
        ("slope-g", 318.0, 36.0, 18.0, "rise", 4.0, 300.0),
    ],
    "buttress-e": [
        ("rim-a", 205.0, 23.0, 38.0, "drop", 1.5, 150.0),
        ("rim-b", 240.0, 25.0, 36.0, "drop", 2.5, 210.0),
        ("rim-c", 275.0, 26.0, 34.0, "drop", 3.0, 270.0),
        ("rim-d", 305.0, 26.0, 32.0, "drop", 3.5, 330.0),
        ("slope-e", 225.0, 34.0, 20.0, "rise", 7.0, 60.0),
        ("slope-f", 280.0, 36.0, 18.0, "rise", 6.0, 240.0),
        ("slope-g", 320.0, 36.0, 16.0, "rise", 5.0, 300.0),
    ],
    "buttress-f": [
        ("rim-a", 200.0, 22.0, 40.0, "drop", 1.0, 120.0),
        ("rim-b", 238.0, 24.0, 38.0, "drop", 2.0, 180.0),
        ("rim-c", 272.0, 25.0, 36.0, "drop", 2.5, 240.0),
        ("rim-d", 306.0, 26.0, 34.0, "drop", 3.0, 300.0),
        ("slope-e", 222.0, 33.0, 22.0, "rise", 7.0, 60.0),
        ("slope-f", 278.0, 35.0, 20.0, "rise", 6.0, 240.0),
        ("slope-g", 318.0, 36.0, 18.0, "rise", 5.0, 300.0),
    ],
    "buttress-g": [
        ("rim-a", 200.0, 20.0, 32.0, "drop", 0.2, 120.0),
        ("rim-b", 235.0, 22.0, 30.0, "drop", 0.8, 160.0),
        ("rim-c", 270.0, 23.0, 28.0, "drop", 1.3, 200.0),
        ("rim-d", 300.0, 23.0, 26.0, "drop", 1.8, 240.0),
        ("slope-e", 225.0, 32.0, 18.0, "rise", 6.0, 60.0),
        ("slope-f", 280.0, 34.0, 16.0, "rise", 5.0, 240.0),
        ("slope-g", 320.0, 33.0, 15.0, "rise", 4.0, 300.0),
    ],
    "buttress-h": [
        ("rim-a", 195.0, 19.0, 34.0, "drop", 0.4, 120.0),
        ("rim-b", 225.0, 21.0, 32.0, "drop", 0.9, 150.0),
        ("rim-c", 255.0, 22.0, 30.0, "drop", 1.4, 180.0),
        ("rim-d", 285.0, 23.0, 28.0, "drop", 1.9, 210.0),
        ("rim-e", 315.0, 22.0, 26.0, "drop", 2.4, 240.0),
        ("slope-f", 220.0, 32.0, 20.0, "rise", 6.0, 60.0),
        ("slope-g", 280.0, 34.0, 17.0, "rise", 5.0, 240.0),
    ],
    "hillside-a": [
        ("front", 180.0, 13.0, 18.0, "drop", 1.25, 120.0),
        ("a", 205.0, 16.0, 24.0, "drop", 2.25, 120.0),
        ("b", 235.0, 18.0, 26.0, "drop", 3.05, 180.0),
        ("c", 265.0, 20.0, 24.0, "drop", 3.55, 240.0),
        ("d", 300.0, 22.0, 22.0, "drop", 5.05, 300.0),
        ("e", 325.0, 24.0, 20.0, "drop", 6.05, 60.0),
    ],
    "hillside-b": [
        ("front", 180.0, 14.0, 20.0, "drop", 1.55, 120.0),
        ("a", 210.0, 15.0, 24.0, "drop", 1.75, 150.0),
        ("b", 240.0, 17.0, 26.0, "drop", 2.55, 180.0),
        ("c", 270.0, 19.0, 24.0, "drop", 3.05, 240.0),
        ("d", 300.0, 21.0, 22.0, "drop", 4.05, 300.0),
        ("e", 330.0, 23.0, 20.0, "drop", 5.05, 60.0),
    ],
    "deep-a": [
        ("front", 180.0, 14.0, 22.0, "drop", 2.0, 120.0),
        ("a", 205.0, 18.0, 30.0, "drop", 2.5, 150.0),
        ("b", 235.0, 20.0, 34.0, "drop", 3.0, 180.0),
        ("c", 275.0, 22.0, 32.0, "drop", 4.0, 240.0),
        ("d", 310.0, 24.0, 28.0, "drop", 5.0, 300.0),
        ("e", 335.0, 26.0, 24.0, "drop", 6.0, 60.0),
    ],
    "deep-b": [
        ("front", 180.0, 13.0, 24.0, "drop", 1.2, 120.0),
        ("a", 200.0, 17.0, 32.0, "drop", 1.8, 150.0),
        ("b", 235.0, 19.0, 36.0, "drop", 2.8, 180.0),
        ("c", 270.0, 21.0, 34.0, "drop", 3.8, 240.0),
        ("d", 305.0, 23.0, 30.0, "drop", 4.8, 300.0),
        ("e", 330.0, 25.0, 26.0, "drop", 5.8, 60.0),
    ],
    "slope-a": [
        ("a", 205.0, 18.0, 26.0, "drop", 2.0, 150.0),
        ("b", 240.0, 22.0, 28.0, "drop", 3.0, 180.0),
        ("c", 280.0, 26.0, 26.0, "drop", 4.5, 240.0),
        ("d", 315.0, 28.0, 24.0, "drop", 6.0, 300.0),
    ],
    "slope-b": [
        ("a", 200.0, 17.0, 28.0, "drop", 1.5, 120.0),
        ("b", 235.0, 21.0, 30.0, "drop", 2.5, 180.0),
        ("c", 270.0, 25.0, 28.0, "drop", 3.8, 240.0),
        ("d", 305.0, 28.0, 26.0, "drop", 5.2, 300.0),
        ("e", 335.0, 30.0, 24.0, "drop", 6.5, 60.0),
    ],
    "buttress-b": [
        ("rim-a", 205.0, 20.0, 38.0, "drop", 0.3, 120.0),
        ("rim-b", 240.0, 22.0, 36.0, "drop", 0.6, 180.0),
        ("rim-c", 275.0, 23.0, 34.0, "drop", 0.8, 240.0),
        ("rim-d", 305.0, 23.0, 32.0, "drop", 1.0, 300.0),
        ("slope-e", 215.0, 32.0, 20.0, "rise", 7.0, 60.0),
        ("slope-f", 275.0, 32.0, 18.0, "rise", 6.0, 240.0),
        ("slope-g", 320.0, 34.0, 16.0, "rise", 5.0, 300.0),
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
    for field_name, specs in SPECS.items():
        pieces = []
        for label, angle, radius, scale, mode, value, yaw in specs:
            a = math.radians(angle)
            x_m = anchor[0] / 100.0 + radius * math.cos(a)
            y_m = anchor[1] / 100.0 + radius * math.sin(a)
            terrain_m = float(terrain.height_m(x_m, y_m))
            top_m = base - value if mode == "drop" else terrain_m + value
            center_rot = rotate_ue_xy(np.asarray([[center[0] * 100.0, center[1] * 100.0, 0.0]]), yaw)[0]
            loc = np.asarray([
                x_m * 100.0 - center_rot[0] * scale,
                y_m * 100.0 - center_rot[1] * scale,
                top_m * 100.0 - seat * 100.0 * scale,
            ])
            pieces.append({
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
            })
        records[field_name] = pieces
    (ROOT / "spec.json").write_text(json.dumps(records, indent=2) + "\n")
    print("CRAG_BUTTRESS_SPEC_OK", ROOT / "spec.json")


if __name__ == "__main__":
    main()
