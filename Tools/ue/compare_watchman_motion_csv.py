#!/usr/bin/env python3
"""Compare planted-ankle continuity in two MotionReview CSV captures.

The CSV foot columns are the real evaluated foot-bone locations written by the
PIE motion review. A foot is considered the same planted contact when both
frames report planted=1 and the cumulative plant counter is unchanged.

Usage:
  python3 Tools/ue/compare_watchman_motion_csv.py \
    --old /path/to/old/motion_review.csv \
    --new /path/to/new/motion_review.csv \
    --stages walk,diag_forward_right,sprint --skip-start 0.3
"""
from __future__ import annotations

import argparse
import csv
import math
import statistics
from pathlib import Path


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def percentile(values: list[float], fraction: float) -> float:
    if not values:
        return -1.0
    ordered = sorted(values)
    index = (len(ordered) - 1) * fraction
    low = int(math.floor(index))
    high = int(math.ceil(index))
    if low == high:
        return ordered[low]
    return ordered[low] * (high - index) + ordered[high] * (index - low)


def load(path: Path) -> list[dict[str, str]]:
    require(path.is_file(), f"Missing CSV: {path}")
    with path.open(newline="", encoding="utf-8-sig") as stream:
        rows = list(csv.DictReader(stream))
    require(rows, f"Empty CSV: {path}")
    headers = set(rows[0])
    required = {
        "time", "stage", "left_planted", "right_planted", "left_plants", "right_plants",
        "left_foot_x", "left_foot_y", "left_foot_z", "right_foot_x", "right_foot_y", "right_foot_z",
    }
    require(required <= headers, f"{path}: missing columns {sorted(required - headers)}")
    return rows


def stage_rows(rows: list[dict[str, str]], stage: str, skip_start: float) -> list[dict[str, str]]:
    selected = [row for row in rows if row["stage"] == stage]
    if not selected:
        return []
    start = float(selected[0]["time"]) + skip_start
    return [row for row in selected if float(row["time"]) >= start - 1.0e-9]


def foot_position(row: dict[str, str], side: str) -> tuple[float, float, float]:
    return (
        float(row[f"{side}_foot_x"]),
        float(row[f"{side}_foot_y"]),
        float(row[f"{side}_foot_z"]),
    )


def same_plant(a: dict[str, str], b: dict[str, str], side: str) -> bool:
    return (a[f"{side}_planted"] == "1" and b[f"{side}_planted"] == "1"
            and int(a[f"{side}_plants"]) == int(b[f"{side}_plants"]))


def deltas(a: dict[str, str], b: dict[str, str], side: str) -> tuple[float, float, float]:
    ax, ay, az = foot_position(a, side)
    bx, by, bz = foot_position(b, side)
    dx, dy, dz = bx - ax, by - ay, bz - az
    return math.sqrt(dx * dx + dy * dy + dz * dz), math.hypot(dx, dy), abs(dz)


def planted_pairs(rows: list[dict[str, str]], side: str) -> list[tuple[dict[str, str], dict[str, str]]]:
    return [(a, b) for a, b in zip(rows, rows[1:]) if same_plant(a, b, side)]


def plant_events(rows: list[dict[str, str]], side: str) -> list[float]:
    times: list[float] = []
    for previous, current in zip(rows, rows[1:]):
        if int(current[f"{side}_plants"]) > int(previous[f"{side}_plants"]):
            times.append(float(current["time"]))
    return times


def plant_intervals(rows: list[dict[str, str]], side: str) -> list[float]:
    times = plant_events(rows, side)
    return [b - a for a, b in zip(times, times[1:])]


def stats(pairs: list[tuple[dict[str, str], dict[str, str]]], side: str) -> dict[str, float]:
    values = [deltas(a, b, side) for a, b in pairs]
    if not values:
        return {"n": 0, "med3d": -1.0, "p953d": -1.0, "max3d": -1.0,
                "medh": -1.0, "medv": -1.0}
    return {
        "n": len(values),
        "med3d": statistics.median(v[0] for v in values),
        "p953d": percentile([v[0] for v in values], 0.95),
        "max3d": max(v[0] for v in values),
        "medh": statistics.median(v[1] for v in values),
        "medv": statistics.median(v[2] for v in values),
    }


def quiet_proxy(rows: list[dict[str, str]]) -> float:
    values: list[float] = []
    for a, b in zip(rows, rows[1:]):
        candidates: list[float] = []
        for side in ("left", "right"):
            if same_plant(a, b, side):
                candidates.append(deltas(a, b, side)[0])
        if candidates:
            values.append(min(candidates))
    return statistics.median(values) if values else -1.0


def fmt(value: float) -> str:
    return "n/a" if value < 0.0 else f"{value:.4f}"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--old", type=Path, required=True)
    parser.add_argument("--new", type=Path, required=True)
    parser.add_argument("--stages", default="walk,diag_forward_right,sprint,walk_after_turn,strafe,back")
    parser.add_argument("--skip-start", type=float, default=0.3)
    parser.add_argument("--fail-on-median-increase", type=float, default=None,
                        help="Fail if any selected stage/side median 3D drift exceeds old by this many cm")
    args = parser.parse_args()

    old_rows = load(args.old)
    new_rows = load(args.new)
    stages = [stage.strip() for stage in args.stages.split(",") if stage.strip()]
    print("stage,side,old_n,new_n,old_med3d_cm,new_med3d_cm,old_p953d_cm,new_p953d_cm,old_medh_cm,new_medh_cm,old_medv_cm,new_medv_cm")
    failures: list[str] = []
    for stage in stages:
        old_stage = stage_rows(old_rows, stage, args.skip_start)
        new_stage = stage_rows(new_rows, stage, args.skip_start)
        if not old_stage or not new_stage:
            print(f"{stage},MISSING")
            continue
        for side in ("left", "right"):
            before = stats(planted_pairs(old_stage, side), side)
            after = stats(planted_pairs(new_stage, side), side)
            print(",".join((
                stage, side, str(int(before["n"])), str(int(after["n"])),
                fmt(before["med3d"]), fmt(after["med3d"]),
                fmt(before["p953d"]), fmt(after["p953d"]),
                fmt(before["medh"]), fmt(after["medh"]),
                fmt(before["medv"]), fmt(after["medv"]),
            )))
            if (args.fail_on_median_increase is not None and before["med3d"] >= 0.0
                    and after["med3d"] > before["med3d"] + args.fail_on_median_increase):
                failures.append(f"{stage}/{side}: {after['med3d']:.4f} > "
                                f"{before['med3d']:.4f} + {args.fail_on_median_increase:.4f} cm")
        old_quiet = quiet_proxy(old_stage)
        new_quiet = quiet_proxy(new_stage)
        print(f"quiet_proxy,{stage},old={fmt(old_quiet)},new={fmt(new_quiet)}")
        print(f"plant_intervals,{stage},old_left={','.join(f'{x:.3f}' for x in plant_intervals(old_stage,'left')) or '-'},"
              f"new_left={','.join(f'{x:.3f}' for x in plant_intervals(new_stage,'left')) or '-'},"
              f"old_right={','.join(f'{x:.3f}' for x in plant_intervals(old_stage,'right')) or '-'},"
              f"new_right={','.join(f'{x:.3f}' for x in plant_intervals(new_stage,'right')) or '-'}")
    if failures:
        raise SystemExit("REGRESSION: " + "; ".join(failures))
    print("COMPARE_OK")


if __name__ == "__main__":
    main()
