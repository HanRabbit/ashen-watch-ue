"""Summarize actual boot-ball movement in one fixed-step straight sprint, not the authored IK target."""

import argparse
import csv
import json
import math
import statistics
from pathlib import Path


def summarize(folder):
    with (folder / "motion_review.csv").open() as f:
        rows = [r for r in csv.DictReader(f) if r["stage"] == "sprint"]
    start = float(rows[0]["time"])
    # Exclude the acceleration and clip crossfade, but keep the stance markers independent of the measured boot.
    steady = [r for r in rows if float(r["time"]) - start >= 0.4]
    median = lambda col: statistics.median(float(r[col]) for r in steady)
    result = {
        "samples": len(steady),
        "median_speed_mps": median("path_speed_mps"),
        "median_steps_per_min": round(120 * median("cadence_hz"), 2),
        "median_step_m": median("stride_m"),
    }
    if "left_ball_x" not in steady[0]:
        return result
    intervals = []
    for side in ["left", "right"]:
        g = []
        for prev, r in zip(steady, steady[1:]):
            p = side + "_planted"
            if r[p] == "1" and (prev[p] == "0" or g):
                g.append(r)
            elif r[p] == "0" and g:
                xy = [tuple(float(i[f"{side}_ball_{c}"]) for c in "xy") for i in g]
                assert len(xy) >= 4
                intervals.append(
                    {
                        "side": side,
                        "frames": [int(g[0]["frame"]), int(g[-1]["frame"])],
                        "max_planar_separation_cm": round(
                            max(math.dist(a, b) for a in xy for b in xy), 3
                        ),
                    }
                )
                g = []
    assert {it["side"] for it in intervals} == {"left", "right"} and max(
        it["max_planar_separation_cm"] for it in intervals
    ) < 2, intervals
    result["fully_observed_supports"] = intervals
    return result


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for k in ["before", "after", "out"]:
        cli.add_argument(k, type=Path)
    a = cli.parse_args()
    j = {
        "window": "straight run, beginning 0.4 s after Shift; both edges of each boot-ball support interval must be observed",
        "before": summarize(a.before),
        "after": summarize(a.after),
    }
    assert abs(j["after"]["median_speed_mps"] - j["before"]["median_speed_mps"]) < 0.01
    a.out.write_text(json.dumps(j, indent=2) + "\n")
