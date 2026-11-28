#!/usr/bin/env python3
"""Analyze the real-input MotionReplay CSV without depending on frame count.

The new replay preserves the old MotionAndCourt prefix
(idle/walk/sprint/stop/strafe/back/settle), then adds turn180,
walk_after_turn, diag_forward_right and diag_stop.

All thresholds below use the recorded time axis and normalized stage windows,
not a fixed row number. The runner uses a fixed 30 Hz step for repeatability;
the same CSV can still be inspected at a different capture rate.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
import sys
from pathlib import Path
from typing import Iterable

REQUIRED_NEW_COLUMNS = {
    "frame", "time", "stage", "cmd_forward", "cmd_strafe", "cmd_sprint",
    "sim_x_m", "sim_y_m", "sim_z_m", "world_x_cm", "world_y_cm", "world_z_cm",
    "actor_yaw_deg", "mesh_world_yaw_deg", "mesh_axis_yaw_deg",
    "mesh_axis_yaw_stage_delta_deg", "mesh_axis_to_actor_deg",
    "actor_forward_x", "actor_forward_y", "actor_right_x", "actor_right_y",
    "control_yaw_deg", "delta_cm", "path_speed_mps", "forward_speed_mps",
    "right_speed_mps", "forward_dot", "gait", "gait_phase", "cadence_hz",
    "stride_m", "measured_speed_mps", "left_planted", "right_planted",
    "left_plants", "right_plants",
}
COMMON_STAGES = ("idle", "walk", "sprint", "stop", "strafe", "back", "settle")
NEW_STAGES = ("turn180", "walk_after_turn", "diag_forward_right", "diag_stop")
EXPECTED_DURATION = {
    "idle": .65, "walk": 1.85, "sprint": 1.55, "stop": .65,
    "strafe": 1.0, "back": .9, "settle": .55,
    "turn180": .9, "walk_after_turn": 1.2,
    "diag_forward_right": 1.2, "diag_stop": .65,
}


def number(row: dict[str, str], key: str, default: float = 0.0) -> float:
    value = row.get(key)
    if value is None or value == "":
        return default
    try:
        return float(value)
    except ValueError:
        return default


def normalize_degrees(value: float) -> float:
    return (value + 180.0) % 360.0 - 180.0


def motion_file(root: Path) -> Path:
    if root.is_file():
        return root
    for name in ("motion_review.csv", "motion.csv"):
        candidate = root / name
        if candidate.exists():
            return candidate
    raise FileNotFoundError(f"no motion_review.csv or motion.csv under {root}")


def load_rows(root: Path) -> tuple[Path, list[dict[str, str]]]:
    path = motion_file(root)
    with path.open(newline="") as handle:
        rows = list(csv.DictReader(handle))
    if not rows:
        raise ValueError(f"empty CSV: {path}")
    return path, rows


def groups(rows: Iterable[dict[str, str]]) -> dict[str, list[dict[str, str]]]:
    result: dict[str, list[dict[str, str]]] = {}
    for row in rows:
        result.setdefault(row.get("stage", ""), []).append(row)
    return result


def time_window(rows: list[dict[str, str]], lo: float = 0.2, hi: float = 0.9) -> list[dict[str, str]]:
    if not rows:
        return []
    start, end = number(rows[0], "time"), number(rows[-1], "time")
    if end <= start:
        return rows
    return [row for row in rows if lo <= (number(row, "time") - start) / (end - start) <= hi] or rows


def positions(rows: list[dict[str, str]]) -> list[tuple[float, float]]:
    result = []
    for row in rows:
        if "world_x_cm" in row and "world_y_cm" in row:
            result.append((number(row, "world_x_cm"), number(row, "world_y_cm")))
        else:
            result.append((number(row, "x_cm"), number(row, "y_cm")))
    return result


def values(rows: list[dict[str, str]], key: str) -> list[float]:
    return [number(row, key) for row in rows]


def median(rows: list[dict[str, str]], key: str) -> float:
    vals = values(rows, key)
    return statistics.median(vals) if vals else 0.0


def stage_metrics(rows: list[dict[str, str]], previous: list[dict[str, str]] | None = None) -> dict:
    if not rows:
        return {}
    first, last = rows[0], rows[-1]
    world = positions(rows)
    travel = sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(world, world[1:]))
    duration = max(0.0, number(last, "time") - number(first, "time"))
    usable = time_window(rows)
    path_key = "path_speed_mps" if "path_speed_mps" in first else "speed_mps"
    actor_delta = normalize_degrees(number(last, "actor_yaw_deg") - number(first, "actor_yaw_deg"))
    control_delta = normalize_degrees(number(last, "control_yaw_deg") - number(first, "control_yaw_deg"))
    mesh_axis_delta = normalize_degrees(number(last, "mesh_axis_yaw_deg") - number(first, "mesh_axis_yaw_deg"))
    if previous:
        actor_delta = normalize_degrees(number(last, "actor_yaw_deg") - number(previous[-1], "actor_yaw_deg"))
        control_delta = normalize_degrees(number(last, "control_yaw_deg") - number(previous[-1], "control_yaw_deg"))
        mesh_axis_delta = normalize_degrees(number(last, "mesh_axis_yaw_deg") - number(previous[-1], "mesh_axis_yaw_deg"))
    result = {
        "samples": len(rows),
        "duration_s": round(duration, 4),
        "travel_cm": round(travel, 3),
        "average_path_speed_mps": round(travel / 100.0 / duration, 4) if duration > 1e-6 else 0.0,
        "median_path_speed_mps": round(median(usable, path_key), 4),
        "median_measured_speed_mps": round(median(usable, "measured_speed_mps"), 4),
        "last_measured_speed_mps": round(number(last, "measured_speed_mps"), 4),
        "last_gait": int(number(last, "gait")),
        "left_plants": int(number(last, "left_plants")),
        "right_plants": int(number(last, "right_plants")),
        "actor_yaw_delta_deg": round(actor_delta, 3),
        "control_yaw_delta_deg": round(control_delta, 3),
        "mesh_axis_yaw_delta_deg": round(mesh_axis_delta, 3),
        "median_mesh_axis_to_actor_deg": round(median(usable, "mesh_axis_to_actor_deg"), 4),
    }
    if "forward_speed_mps" in first:
        result.update({
            "median_forward_speed_mps": round(median(usable, "forward_speed_mps"), 4),
            "median_right_speed_mps": round(median(usable, "right_speed_mps"), 4),
            "median_forward_dot": round(median(usable, "forward_dot"), 4),
            "last_left_planted": int(number(last, "left_planted")),
            "last_right_planted": int(number(last, "right_planted")),
        })
    return result


def turn_metrics(rows: list[dict[str, str]], previous: list[dict[str, str]] | None = None) -> dict:
    """Measure the authored 180 turn without pretending root/aim equals mesh every tick.

    Root/control yaw is allowed to lead the skeleton. The physical evidence is
    kept in the CSV; this summary uses a tail-only steady window for alignment,
    while still requiring the final direction to be correct.
    """
    if not rows:
        return {}
    start_time = number(rows[0], "time")
    end_time = number(rows[-1], "time")
    duration = max(0.0, end_time - start_time)
    start_actor = number(previous[-1], "actor_yaw_deg") if previous else number(rows[0], "actor_yaw_deg")
    start_mesh = number(previous[-1], "mesh_axis_yaw_deg") if previous else number(rows[0], "mesh_axis_yaw_deg")
    target_actor = number(rows[-1], "actor_yaw_deg")
    expected_delta = normalize_degrees(target_actor - start_actor)
    mesh = [number(row, "mesh_axis_yaw_deg") for row in rows]
    actor = [number(row, "actor_yaw_deg") for row in rows]
    control = [number(row, "control_yaw_deg") for row in rows]
    errors = [abs(normalize_degrees(value - target_actor)) for value in mesh]
    times = [number(row, "time") - start_time for row in rows]
    progress = [normalize_degrees(value - start_mesh) for value in mesh]
    direction = 1.0 if expected_delta >= 0.0 else -1.0
    overshoot = max([0.0] + [direction * (value - expected_delta) for value in progress])

    def settled_time(tolerance: float) -> float | None:
        for index in range(len(errors)):
            if all(error <= tolerance for error in errors[index:]):
                return round(times[index], 4)
        return None

    steady_start = max(0.0, duration - 0.30)
    steady_indices = [i for i, t in enumerate(times) if t >= steady_start - 1e-6]
    steady_errors = [errors[i] for i in steady_indices]
    peak_rate = 0.0
    peak_step = 0.0
    for first, second in zip(rows, rows[1:]):
        dt = number(second, "time") - number(first, "time")
        angle = abs(normalize_degrees(
            number(second, "mesh_axis_yaw_deg") - number(first, "mesh_axis_yaw_deg")))
        peak_step = max(peak_step, angle)
        if dt > 1e-6:
            peak_rate = max(peak_rate, angle / dt)

    final_error = errors[-1]
    final_actor_control_error = abs(normalize_degrees(actor[-1] - control[-1]))
    mesh_delta_abs_error = abs(abs(normalize_degrees(mesh[-1] - start_mesh)) - abs(expected_delta))
    return {
        "start_s": round(start_time, 4),
        "duration_s": round(duration, 4),
        "start_actor_yaw_deg": round(start_actor, 3),
        "start_mesh_axis_yaw_deg": round(start_mesh, 3),
        "target_actor_yaw_deg": round(target_actor, 3),
        "expected_actor_delta_deg": round(expected_delta, 3),
        "mesh_axis_delta_deg": round(normalize_degrees(mesh[-1] - start_mesh), 3),
        "mesh_delta_abs_error_deg": round(mesh_delta_abs_error, 3),
        "settled_time_2deg_s": settled_time(2.0),
        "settled_time_0_5deg_s": settled_time(0.5),
        "steady_window_s": round(steady_start, 4),
        "steady_window_samples": len(steady_errors),
        "steady_max_abs_error_deg": round(max(steady_errors) if steady_errors else 0.0, 4),
        "steady_median_abs_error_deg": round(statistics.median(steady_errors) if steady_errors else 0.0, 4),
        "final_abs_error_deg": round(final_error, 4),
        "final_actor_control_error_deg": round(final_actor_control_error, 4),
        "angular_peak_deg_s": round(peak_rate, 2),
        "angular_peak_step_deg": round(peak_step, 3),
        "overshoot_deg": round(overshoot, 3),
        "raw_samples": len(rows),
    }


def add_check(checks: list[dict], name: str, ok: bool, detail: str) -> None:
    checks.append({"name": name, "ok": bool(ok), "detail": detail})


def run_checks(rows: list[dict[str, str]]) -> tuple[dict, list[dict]]:
    stages = groups(rows)
    missing = [stage for stage in COMMON_STAGES + NEW_STAGES if not stages.get(stage)]
    checks: list[dict] = []
    add_check(checks, "all replay stages present", not missing, f"missing={missing}")
    if missing:
        return {}, checks

    metrics = {}
    previous = None
    for stage in COMMON_STAGES + NEW_STAGES:
        metrics[stage] = stage_metrics(stages[stage], previous)
        previous = stages[stage]
    turn = turn_metrics(stages["turn180"], stages["settle"])
    metrics["turn180"]["turn_metrics"] = turn

    times = [number(row, "time") for row in rows]
    monotonic = all(b >= a for a, b in zip(times, times[1:]))
    max_gap = max((b - a for a, b in zip(times, times[1:])), default=0.0)
    add_check(checks, "CSV time is monotonic", monotonic, "time is nondecreasing")
    add_check(checks, "CSV has real repeated samples", len(rows) >= 120, f"samples={len(rows)}")
    add_check(checks, "frame capture is not a single static tick", max_gap < 0.25, f"max_gap_s={max_gap:.4f}")

    travel_facing=rows[0].get("travel_facing")=="1"
    expected_pairs = [
        ("idle", lambda m: m["median_path_speed_mps"] < 0.12 and m["travel_cm"] < 8.0),
        ("walk", lambda m: 1.10 <= m["average_path_speed_mps"] <= 2.45 and m["median_forward_dot"] > .82),
        ("sprint", lambda m: m["average_path_speed_mps"] > 2.35 and m["median_forward_dot"] > .82),
        ("stop", lambda m: m["last_measured_speed_mps"] < .35 and m["last_gait"] == 0),
        ("strafe", lambda m: m["median_right_speed_mps"] > .55 and abs(m["median_forward_speed_mps"]) < .35),
        ("back", lambda m: m["median_forward_speed_mps"] < -.55),
        ("settle", lambda m: m["last_measured_speed_mps"] < .35 and m["last_gait"] == 0),
        ("turn180", lambda m: abs(m["actor_yaw_delta_deg"]) > 160.0 and abs(m["control_yaw_delta_deg"]) > 160.0 and (abs(m["mesh_axis_yaw_delta_deg"]) < 2.0 if travel_facing else abs(m["mesh_axis_yaw_delta_deg"]) > 160.0)),
        ("walk_after_turn", lambda m: m["median_forward_speed_mps"] > .55 and m["median_forward_dot"] > .82),
        ("diag_forward_right", lambda m: m["median_forward_speed_mps"] > .35 and m["median_right_speed_mps"] > .35),
        ("diag_stop", lambda m: m["last_measured_speed_mps"] < .35 and m["last_gait"] == 0),
    ]
    for stage, predicate in expected_pairs:
        m = metrics[stage]
        ok = predicate(m)
        add_check(checks, f"{stage} motion contract", ok, json.dumps(m, ensure_ascii=False, separators=(",", ":")))

    walk_speed = max(metrics["walk"]["average_path_speed_mps"], 1e-6)
    sprint_speed = metrics["sprint"]["average_path_speed_mps"]
    add_check(
        checks,
        "walk to run transition ratio",
        sprint_speed > walk_speed * 1.35,
        f"walk={walk_speed:.3f}, sprint={sprint_speed:.3f}, ratio={sprint_speed / walk_speed:.3f}",
    )

    forward_axis_bad = []
    yaw_bad = []
    stage_of = {id(row): row.get("stage", "") for row in rows}
    for row in rows:
        fx, fy = number(row, "actor_forward_x"), number(row, "actor_forward_y")
        rx, ry = number(row, "actor_right_x"), number(row, "actor_right_y")
        if abs(math.hypot(fx, fy) - 1.0) > .02 or abs(math.hypot(rx, ry) - 1.0) > .02 or abs(fx * rx + fy * ry) > .03:
            forward_axis_bad.append(row.get("frame", "?"))
        if stage_of[id(row)] != "turn180":
            yaw_error = abs(normalize_degrees(number(row, "actor_yaw_deg") - number(row, "control_yaw_deg")))
            if yaw_error > 5.0:
                yaw_bad.append((row.get("frame", "?"), round(yaw_error, 2)))
    add_check(checks, "actor forward/right axes are orthonormal", not forward_axis_bad, f"bad_frames={forward_axis_bad[:8]}")
    add_check(checks, "actor facing tracks controller facing outside turn", not yaw_bad, f"bad_frames={yaw_bad[:8]}")
    if travel_facing:
        segment=stages.get('reverse_on_move',[])
        if segment:
            metrics['advance']=stage_metrics(stages['advance'],stages['diag_stop'])
            metrics['reverse_on_move']=stage_metrics(segment,stages['advance'])
            metrics['reverse_stop']=stage_metrics(stages['reverse_stop'],segment)
            y=[number(r,'mesh_axis_yaw_deg') for r in [stages['advance'][-1],*segment]]
            steps=[abs(normalize_degrees(b-a)) for a,b in zip(y,y[1:])]; steps_moving=sum(v>.25 for v in steps)
            add_check(checks,'direct W to S brakes and turns before resuming', abs(normalize_degrees(y[-1]-y[0]))>174 and max(steps)<20 and steps_moving>=8 and min(number(r,'path_speed_mps') for r in segment[:12])<.3, f'{steps_moving} intermediate steps, peak {max(steps):.2f} degrees/frame')
        else: add_check(checks,'direct W to S captured',False,'no reversal stage')
        for key,angle in [('walk',0),('sprint',0),('strafe',90),('back',180),('walk_after_turn',0),('diag_forward_right',45)]:
            segment=stages[key]; end_err=max(abs(normalize_degrees(number(r,'mesh_axis_to_actor_deg')-angle)) for r in segment[-4:]);
            add_check(checks,key+' body ends facing input',end_err<2,f'worst tail error {end_err:.3f} deg')
            if key in ('strafe','back','diag_forward_right'):
                yaws=[number(r,'mesh_axis_yaw_deg') for r in segment];steps=[abs(normalize_degrees(b-a)) for a,b in zip(yaws,yaws[1:])];changed=sum(v>.25 for v in steps)
                add_check(checks,key+' is a gradual turn rather than a snap',changed>=4 and max(steps)<20,f'{changed} intermediate steps; peak {max(steps):.2f} degrees/frame')
        add_check(checks,'free look leaves idle boots facing their last travel direction',abs(metrics['turn180']['mesh_axis_yaw_delta_deg'])<2,json.dumps(metrics['turn180']['mesh_axis_yaw_delta_deg']))
    else:
        mesh_axis_bad = []
        for row in rows:
            if stage_of[id(row)] == "turn180":
                # Root/control yaw intentionally leads the skeletal turn. The raw
                # mesh lag remains in CSV and is measured by turn_metrics below.
                continue
            mesh_axis_error = abs(number(row, "mesh_axis_to_actor_deg"))
            if mesh_axis_error > 5.0:
                mesh_axis_bad.append((row.get("frame", "?"), round(mesh_axis_error, 2)))
        add_check(checks, "corrected mesh axis tracks actor facing outside turn", not mesh_axis_bad, f"bad_frames={mesh_axis_bad[:8]}")

        add_check(
            checks,
            "turn180 settles to a stable mesh-facing tail",
            turn["steady_window_samples"] >= 2 and turn["steady_max_abs_error_deg"] <= 5.0,
            json.dumps(turn, ensure_ascii=False, separators=(",", ":")),
        )
        add_check(
            checks,
            "turn180 final mesh facing is correct",
            turn["final_abs_error_deg"] <= 2.0
            and turn["mesh_delta_abs_error_deg"] <= 2.0
            and turn["final_actor_control_error_deg"] <= 2.0,
            f"final_error={turn['final_abs_error_deg']} mesh_delta={turn['mesh_axis_delta_deg']} expected={turn['expected_actor_delta_deg']} delta_abs_err={turn['mesh_delta_abs_error_deg']} actor_control={turn['final_actor_control_error_deg']}",
        )
        add_check(
            checks,
            "turn180 completion time is measurable",
            turn["settled_time_2deg_s"] is not None and turn["settled_time_2deg_s"] <= turn["duration_s"],
            f"settled_2deg_s={turn['settled_time_2deg_s']} duration_s={turn['duration_s']}",
        )
        add_check(
            checks,
            "turn180 overshoot is bounded",
            turn["overshoot_deg"] <= 10.0,
            f"overshoot_deg={turn['overshoot_deg']} angular_peak_deg_s={turn['angular_peak_deg_s']} peak_step_deg={turn['angular_peak_step_deg']}",
        )

    durations = {stage: metrics[stage]["duration_s"] for stage in COMMON_STAGES + NEW_STAGES}
    return {"metrics": metrics, "duration_s": durations}, checks


def film_summary(root: Path) -> dict | None:
    film = (root if root.is_dir() else root.parent) / "film"
    index_path = film / "index.csv"
    frames_dir = film / "frames"
    stages_dir = film / "stages"
    if not index_path.exists():
        return None
    with index_path.open(newline="") as handle:
        index = list(csv.DictReader(handle))
    frame_files = sorted(frames_dir.glob("*.png")) if frames_dir.exists() else []
    stage_files = sorted(stages_dir.glob("*.png")) if stages_dir.exists() else []
    expected_frames = {f"{int(number(row, 'film_frame')):04d}.png" for row in index}
    actual_frames = {path.name for path in frame_files}
    stage_names = {path.name for path in stage_files}
    # Stage prefixes are stable and easier to check than the descriptive suffix.
    missing_stage_keys = []
    for i, stage in enumerate(COMMON_STAGES + NEW_STAGES):
        if not any(name.startswith(f"{i:02d}_") for name in stage_names):
            missing_stage_keys.append(stage)
    return {
        "index_rows": len(index),
        "frame_pngs": len(frame_files),
        "stage_pngs": len(stage_files),
        "missing_frames": sorted(expected_frames - actual_frames)[:8],
        "extra_frames": sorted(actual_frames - expected_frames)[:8],
        "missing_stage_keys": missing_stage_keys,
        "stable_samples_only": False,
    }


def baseline_compare(baseline_rows: list[dict[str, str]], current_metrics: dict) -> dict:
    base_stages = groups(baseline_rows)
    has_new_columns = "mesh_axis_yaw_deg" in baseline_rows[0]
    comparison_stages = COMMON_STAGES + NEW_STAGES if has_new_columns else COMMON_STAGES
    common = [stage for stage in comparison_stages if base_stages.get(stage)]
    result = {
        "comparison_scope": "all_11" if has_new_columns else "legacy_prefix",
        "common_stages": common,
        "stages": {},
        "checks": [],
    }
    previous = None
    for stage in comparison_stages:
        if not base_stages.get(stage) or stage not in current_metrics:
            continue
        base = stage_metrics(base_stages[stage], previous)
        current = current_metrics[stage]
        base_speed = max(base["average_path_speed_mps"], 1e-6)
        current_speed = current["average_path_speed_mps"]
        stage_diff = {
            "baseline_average_path_speed_mps": round(base_speed, 4),
            "current_average_path_speed_mps": round(current_speed, 4),
            "speed_ratio": round(current_speed / base_speed, 4),
            "baseline_travel_cm": base["travel_cm"],
            "current_travel_cm": current["travel_cm"],
            "duration_delta_s": round(current["duration_s"] - base["duration_s"], 4),
        }
        if has_new_columns:
            stage_diff.update({
                "baseline_forward_speed_mps": base.get("median_forward_speed_mps", 0.0),
                "current_forward_speed_mps": current.get("median_forward_speed_mps", 0.0),
                "baseline_right_speed_mps": base.get("median_right_speed_mps", 0.0),
                "current_right_speed_mps": current.get("median_right_speed_mps", 0.0),
                "baseline_mesh_axis_yaw_delta_deg": base.get("mesh_axis_yaw_delta_deg", 0.0),
                "current_mesh_axis_yaw_delta_deg": current.get("mesh_axis_yaw_delta_deg", 0.0),
            })
            if stage == "turn180":
                base_turn = turn_metrics(base_stages[stage], previous)
                current_turn = current.get("turn_metrics", {})
                stage_diff["baseline_turn"] = base_turn
                stage_diff["current_turn"] = current_turn
                result["checks"].append({
                    "name": "baseline turn180 steady tail and final facing",
                    "ok": (
                        base_turn.get("steady_max_abs_error_deg", 999.0) <= 5.0
                        and base_turn.get("final_abs_error_deg", 999.0) <= 2.0
                        and current_turn.get("steady_max_abs_error_deg", 999.0) <= 5.0
                        and current_turn.get("final_abs_error_deg", 999.0) <= 2.0
                    ),
                    "detail": f"baseline={json.dumps(base_turn, ensure_ascii=False)} current={json.dumps(current_turn, ensure_ascii=False)}",
                })
                result["checks"].append({
                    "name": "baseline turn180 completion/peak/overshoot telemetry",
                    "ok": (
                        base_turn.get("settled_time_2deg_s") is not None
                        and current_turn.get("settled_time_2deg_s") is not None
                        and abs(base_turn.get("settled_time_2deg_s", 0.0) - current_turn.get("settled_time_2deg_s", 0.0)) <= .25
                        and abs(base_turn.get("overshoot_deg", 0.0) - current_turn.get("overshoot_deg", 0.0)) <= 5.0
                    ),
                    "detail": f"baseline_completion={base_turn.get('settled_time_2deg_s')} current_completion={current_turn.get('settled_time_2deg_s')} baseline_peak={base_turn.get('angular_peak_deg_s')} current_peak={current_turn.get('angular_peak_deg_s')} baseline_overshoot={base_turn.get('overshoot_deg')} current_overshoot={current_turn.get('overshoot_deg')}",
                })
        result["stages"][stage] = stage_diff
        result["checks"].append({
            "name": f"baseline {stage} input duration is comparable",
            "ok": abs(current["duration_s"] - base["duration_s"]) <= .35,
            "detail": f"current={current['duration_s']:.3f}, baseline={base['duration_s']:.3f}",
        })
        if stage in {"walk", "sprint"}:
            ok = .70 <= current_speed / base_speed <= 1.40
            result["checks"].append({
                "name": f"baseline {stage} speed is comparable",
                "ok": ok,
                "detail": f"ratio={current_speed / base_speed:.3f}",
            })
        if has_new_columns and stage in {"turn180", "walk_after_turn", "diag_forward_right", "diag_stop"}:
            result["checks"].append({
                "name": f"baseline {stage} direction telemetry is comparable",
                "ok": (
                    abs(current.get("median_forward_speed_mps", 0.0) - base.get("median_forward_speed_mps", 0.0)) <= .30
                    and abs(current.get("median_right_speed_mps", 0.0) - base.get("median_right_speed_mps", 0.0)) <= .30
                ),
                "detail": (
                    f"forward current/base={current.get('median_forward_speed_mps', 0.0):.3f}/"
                    f"{base.get('median_forward_speed_mps', 0.0):.3f}, "
                    f"right current/base={current.get('median_right_speed_mps', 0.0):.3f}/"
                    f"{base.get('median_right_speed_mps', 0.0):.3f}"
                ),
            })
        previous = base_stages[stage]
    return result

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--after", required=True, type=Path, help="new replay output dir/file")
    parser.add_argument("--before-replay", type=Path, help="same-schema 11-stage MotionReplay output dir/file")
    parser.add_argument("--baseline", type=Path, help="legacy MotionAndCourt output dir/file (motion.csv)")
    parser.add_argument("--output", type=Path, help="JSON output; default <after>/motion_analysis.json")
    args = parser.parse_args()

    current_path, rows = load_rows(args.after)
    missing = sorted(REQUIRED_NEW_COLUMNS - set(rows[0]))
    if missing:
        raise SystemExit(f"CSV missing required columns: {missing}")
    current, checks = run_checks(rows)
    film = film_summary(args.after)
    if film is not None:
        add_check(checks, "film frame index matches PNG count", film["index_rows"] == film["frame_pngs"], json.dumps(film, ensure_ascii=False, separators=(",", ":")))
        add_check(checks, "film has a stage key for every replay stage", not film["missing_stage_keys"], f"missing={film['missing_stage_keys']}")
        add_check(checks, "film frame files are contiguous with index", not film["missing_frames"] and not film["extra_frames"], f"missing={film['missing_frames']} extra={film['extra_frames']}")
    if not current:
        report = {"csv": str(current_path), "checks": checks}
        print(json.dumps(report, ensure_ascii=False, indent=2))
        return 1

    report = {
        "schema": 1,
        "source_csv": str(current_path),
        "input": "W walk; W+Shift run; release stop; D strafe; S back; scripted 180 control turn; W after turn; W+D diagonal; release",
        "capture": "real PIE PlayerController::InputKey; no direct Walker/bone mutation",
        "timing": "time-axis checks; 30 Hz fixed-step runner expected but not required",
        "stages": current["metrics"],
        "checks": checks,
        "film": film,
    }
    before = args.before_replay or args.baseline
    if before:
        baseline_path, baseline_rows = load_rows(before)
        report["before_replay_csv"] = str(baseline_path)
        report["before_replay"] = baseline_compare(baseline_rows, current["metrics"])
        checks.extend(report["before_replay"]["checks"])

    output = args.output or (args.after if args.after.is_dir() else args.after.parent) / "motion_analysis.json"
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    failed = [check for check in checks if not check["ok"]]
    summary = {
        "csv": str(current_path),
        "checks": len(checks),
        "failed": len(failed),
        "analysis": str(output),
        "stages": {stage: round(m["average_path_speed_mps"], 3) for stage, m in current["metrics"].items()},
    }
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
