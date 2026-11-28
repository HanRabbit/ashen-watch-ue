#!/usr/bin/env python3
"""Analyze the narrow real-input lantern grip fixture.

The UE test writes lantern_review.csv plus a small set of viewport stills.
This script is deliberately offline: it reads those files, measures the
grip point computed as Lerp(RightHand wrist, RightHandMiddle1, 0.75) - 1 cm Z,
the retained wrist-to-handle gap, raised-grip height, actual lantern light
visibility/oil/flicker telemetry, and compares the lit/off stills with ffmpeg.
It never starts UE and never substitutes a captured stage still for telemetry.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import shutil
import statistics
import subprocess
import sys
from pathlib import Path
from typing import Iterable

STAGES = (
    "on_idle",
    "f_off",
    "f_on",
    "rmb_raised",
    "walk_raised",
    "rmb_release",
    "f_off_final",
)
REQUIRED_COLUMNS = {
    "frame", "time", "stage", "w_down", "rmb_down", "day_has_lantern",
    "day_lantern_on", "day_lantern_raised", "lantern_oil", "handle_x_cm",
    "handle_y_cm", "handle_z_cm", "lantern_mesh_visible", "held_light_visible",
    "held_light_intensity", "held_light_radius_cm", "character_light_visible",
    "character_light_intensity", "world_x_cm", "world_y_cm", "world_z_cm",
    "gait", "path_speed_mps",
}
NEW_GRIP_COLUMNS = {
    "wrist_bone", "middle_bone", "grip_mode", "wrist_x_cm", "wrist_y_cm",
    "wrist_z_cm", "wrist_to_handle_gap_cm", "grip_x_cm", "grip_y_cm",
    "grip_z_cm", "grip_gap_cm", "grip_height_cm",
}
NEW_ARM_COLUMNS = {
    "shoulder_bone", "shoulder_x_cm", "shoulder_y_cm", "shoulder_z_cm",
    "shoulder_height_cm", "wrist_height_cm",
}
FOREARM_COLUMNS = {"forearm_x_cm", "forearm_y_cm", "forearm_z_cm"}
LEGACY_GRIP_COLUMNS = {"hand_bone", "hand_x_cm", "hand_y_cm", "hand_z_cm", "hand_height_cm"}
STILL_PAIRS = (
    ("on_idle", "f_off"),
    ("f_on", "f_off"),
    ("f_on", "f_off_final"),
)


def number(row: dict[str, str], key: str, default: float = 0.0) -> float:
    value = row.get(key)
    if value is None or value == "":
        return default
    try:
        return float(value)
    except ValueError:
        return default


def integer(row: dict[str, str], key: str, default: int = 0) -> int:
    return int(round(number(row, key, default)))


def has_column(row: dict[str, str], key: str) -> bool:
    return key in row


def legacy_hand_gap(row: dict[str, str]) -> float:
    if has_column(row, "hand_to_handle_gap_cm"):
        return number(row, "hand_to_handle_gap_cm")
    hand = (number(row, "hand_x_cm"), number(row, "hand_y_cm"), number(row, "hand_z_cm"))
    handle = (number(row, "handle_x_cm"), number(row, "handle_y_cm"), number(row, "handle_z_cm"))
    return math.sqrt(sum((a - b) ** 2 for a, b in zip(hand, handle)))


def grip_gap(row: dict[str, str]) -> float:
    if has_column(row, "grip_gap_cm"):
        return number(row, "grip_gap_cm")
    # Legacy fixture: the old wrist point was the only measurable grip proxy.
    return legacy_hand_gap(row)


def wrist_gap(row: dict[str, str]) -> float:
    if has_column(row, "wrist_to_handle_gap_cm"):
        return number(row, "wrist_to_handle_gap_cm")
    return legacy_hand_gap(row)


def grip_z(row: dict[str, str]) -> float:
    if has_column(row, "grip_z_cm"):
        return number(row, "grip_z_cm")
    return number(row, "hand_z_cm")


def wrist_z(row: dict[str, str]) -> float:
    if has_column(row, "wrist_z_cm"):
        return number(row, "wrist_z_cm")
    return number(row, "hand_z_cm")


def median(values: Iterable[float]) -> float:
    vals = [value for value in values if math.isfinite(value)]
    return statistics.median(vals) if vals else 0.0


def p95(values: Iterable[float]) -> float:
    vals = sorted(value for value in values if math.isfinite(value))
    if not vals:
        return 0.0
    index = min(len(vals) - 1, math.ceil(len(vals) * 0.95) - 1)
    return vals[index]


def find_csv(input_path: Path) -> Path:
    if input_path.is_file():
        return input_path
    candidate = input_path / "lantern_review.csv"
    if candidate.is_file():
        return candidate
    raise FileNotFoundError(f"no lantern_review.csv under {input_path}")


def load_rows(
    input_path: Path,
    restore_old_short_schema: bool = False,
) -> tuple[Path, list[dict[str, str]], dict]:
    path = find_csv(input_path)
    with path.open(newline="", encoding="utf-8-sig") as handle:
        raw_rows = list(csv.reader(handle))
    if not raw_rows:
        raise ValueError(f"empty CSV: {path}")
    header = [value.strip() for value in raw_rows[0]]
    data_rows = raw_rows[1:]
    if not data_rows:
        raise ValueError(f"empty CSV data: {path}")

    schema_info = {
        "source": "exact",
        "header_columns": len(header),
        "row_columns": len(header),
        "restored_old_short_schema": False,
    }
    widths = sorted({len(row) for row in data_rows})
    bad_rows = [index + 2 for index, row in enumerate(data_rows) if len(row) != len(header)]
    if bad_rows:
        known_old = (
            restore_old_short_schema
            and len(header) == 36
            and all(len(row) == 33 for row in data_rows)
            and header[22:25] == ["handle_x_cm", "handle_y_cm", "handle_z_cm"]
        )
        if not known_old:
            raise ValueError(
                f"{path}: CSV width mismatch: header={len(header)}, data={widths}; "
                "refusing to silently remap values; use --restore-old-short-schema only for known old captures"
            )
        # Old captures were written with the 36-column header below, but the
        # fixture omitted handle_x/y/z before the light/mesh/world fields. The
        # three values are inserted as empty placeholders at their declared
        # header positions; no value is invented and the repair is recorded in
        # input_schema. All subsequent shifted values are remapped by header.
        data_rows = [row[:22] + ["", "", ""] + row[22:] for row in data_rows]
        schema_info = {
            "source": "old_short_36_header_33_rows_missing_handle_xyz",
            "header_columns": 36,
            "row_columns": 33,
            "restored_old_short_schema": True,
            "repair": "insert empty handle_x/y/z at header positions 22..24; remap shifted fields by header",
        }

    rows = [dict(zip(header, row)) for row in data_rows]
    if not rows:
        raise ValueError(f"empty CSV data: {path}")
    missing = sorted(REQUIRED_COLUMNS - set(rows[0]))
    if missing:
        raise ValueError(f"{path}: missing columns: {missing}")
    schema_info["row_columns_after_read"] = len(data_rows[0])
    return path, rows, schema_info


def groups(rows: list[dict[str, str]]) -> dict[str, list[dict[str, str]]]:
    result: dict[str, list[dict[str, str]]] = {}
    for row in rows:
        result.setdefault(row.get("stage", ""), []).append(row)
    return result


def path_travel(rows: list[dict[str, str]]) -> float:
    world = [(number(row, "world_x_cm"), number(row, "world_y_cm")) for row in rows]
    return sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(world, world[1:]))


def wrist_bend_angle(row: dict[str, str]) -> float | None:
    if not FOREARM_COLUMNS.issubset(row):
        return None
    forearm = (number(row, "forearm_x_cm"), number(row, "forearm_y_cm"), number(row, "forearm_z_cm"))
    wrist = (number(row, "wrist_x_cm"), number(row, "wrist_y_cm"), number(row, "wrist_z_cm"))
    grip = (number(row, "grip_x_cm"), number(row, "grip_y_cm"), number(row, "grip_z_cm"))
    # Recover RightHandMiddle1 from the measured grip formula:
    # grip = Lerp(wrist, middle, .75) - (0,0,1).
    middle = tuple(wrist[i] + ((grip[i] + (1.0 if i == 2 else 0.0)) - wrist[i]) / 0.75 for i in range(3))
    a = tuple(wrist[i] - forearm[i] for i in range(3))
    b = tuple(middle[i] - wrist[i] for i in range(3))
    aa = math.sqrt(sum(value * value for value in a))
    bb = math.sqrt(sum(value * value for value in b))
    if aa < 1.0e-6 or bb < 1.0e-6:
        return None
    cosine = max(-1.0, min(1.0, sum(a[i] * b[i] for i in range(3)) / (aa * bb)))
    return math.degrees(math.acos(cosine))


def active_prefix(rows: list[dict[str, str]]) -> list[dict[str, str]]:
    start = None
    for index, row in enumerate(rows):
        if integer(row, "w_down") and integer(row, "rmb_down") and integer(row, "day_lantern_raised"):
            start = index
            break
    if start is None:
        return []
    result = []
    for row in rows[start:]:
        if not (integer(row, "w_down") and integer(row, "rmb_down") and integer(row, "day_lantern_raised")):
            break
        result.append(row)
    return result


def stage_metrics(rows: list[dict[str, str]]) -> dict:
    if not rows:
        return {}
    start, end = number(rows[0], "time"), number(rows[-1], "time")
    travel = path_travel(rows)
    active_raised = active_prefix(rows)
    active_raised_travel = path_travel(active_raised)
    active_flags = [
        integer(row, "w_down") and integer(row, "rmb_down") and integer(row, "day_lantern_raised")
        for row in active_raised
    ]
    active_grip_heights = [grip_z(row) for row in active_raised]
    last = rows[-1]
    last_flags = (integer(last, "w_down"), integer(last, "rmb_down"), integer(last, "day_lantern_raised"))
    active_last = active_raised[-1] if active_raised else last
    active_last_flags = (
        integer(active_last, "w_down"),
        integer(active_last, "rmb_down"),
        integer(active_last, "day_lantern_raised"),
    )
    last_grip_z = grip_z(last)
    gaps = [grip_gap(row) for row in rows]
    wrist_gaps = [wrist_gap(row) for row in rows]
    grip_heights = [grip_z(row) for row in rows]
    wrist_abs_z = [wrist_z(row) for row in rows]
    handle_z = [number(row, "handle_z_cm") for row in rows]
    shoulder_heights = [number(row, "shoulder_height_cm") for row in rows]
    wrist_heights = [number(row, "wrist_height_cm") for row in rows]
    wrist_bend_angles = [angle for row in rows if (angle := wrist_bend_angle(row)) is not None]
    intensities = [number(row, "held_light_intensity") for row in rows]
    visible = [integer(row, "held_light_visible") for row in rows]
    mesh_visible = [integer(row, "lantern_mesh_visible") for row in rows]
    character_visible = [integer(row, "character_light_visible") for row in rows]
    oil = [number(row, "lantern_oil") for row in rows]
    return {
        "samples": len(rows),
        "duration_s": round(max(0.0, end - start), 4),
        "travel_cm": round(travel, 3),
        "active_raised_samples": len(active_raised),
        "active_raised_travel_cm": round(active_raised_travel, 3),
        "active_raised_flags_fraction": round(sum(1 for value in active_flags if value) / len(active_flags), 4) if active_flags else 0.0,
        "active_raised_last_sample": all(active_last_flags) if active_raised else False,
        "active_raised_grip_z_median_cm": round(median(active_grip_heights), 3),
        "raw_last_w_down": last_flags[0],
        "raw_last_rmb_down": last_flags[1],
        "raw_last_day_raised": last_flags[2],
        "raw_last_grip_z_cm": round(last_grip_z, 3),
        "gpu_stage_end_valid": all(last_flags),
        "grip_gap_max_cm": round(max(gaps, default=0.0), 3),
        "grip_gap_median_cm": round(median(gaps), 3),
        "grip_gap_p95_cm": round(p95(gaps), 3),
        "wrist_to_handle_gap_max_cm": round(max(wrist_gaps, default=0.0), 3),
        "wrist_to_handle_gap_median_cm": round(median(wrist_gaps), 3),
        "wrist_to_handle_gap_p95_cm": round(p95(wrist_gaps), 3),
        "grip_z_min_cm": round(min(grip_heights, default=0.0), 3),
        "grip_z_max_cm": round(max(grip_heights, default=0.0), 3),
        "grip_z_median_cm": round(median(grip_heights), 3),
        "wrist_z_min_cm": round(min(wrist_abs_z, default=0.0), 3),
        "wrist_z_max_cm": round(max(wrist_abs_z, default=0.0), 3),
        "wrist_z_median_cm": round(median(wrist_abs_z), 3),
        "shoulder_height_median_cm": round(median(shoulder_heights), 3),
        "wrist_height_median_cm": round(median(wrist_heights), 3),
        "wrist_bend_median_deg": round(median(wrist_bend_angles), 2) if wrist_bend_angles else None,
        "wrist_bend_min_deg": round(min(wrist_bend_angles), 2) if wrist_bend_angles else None,
        "wrist_bend_max_deg": round(max(wrist_bend_angles), 2) if wrist_bend_angles else None,
        "handle_z_median_cm": round(median(handle_z), 3),
        "held_light_visible_fraction": round(sum(visible) / len(visible), 4),
        "lantern_mesh_visible_fraction": round(sum(mesh_visible) / len(mesh_visible), 4),
        "character_light_visible_fraction": round(sum(character_visible) / len(character_visible), 4),
        "held_light_intensity_min": round(min(intensities, default=0.0), 3),
        "held_light_intensity_max": round(max(intensities, default=0.0), 3),
        "held_light_intensity_median": round(median(intensities), 3),
        "held_light_intensity_peak_to_peak": round(max(intensities, default=0.0) - min(intensities, default=0.0), 3),
        "oil_start": round(oil[0], 4),
        "oil_end": round(oil[-1], 4),
        "oil_delta": round(oil[-1] - oil[0], 4),
        "day_on_fraction": round(sum(integer(row, "day_lantern_on") for row in rows) / len(rows), 4),
        "day_raised_fraction": round(sum(integer(row, "day_lantern_raised") for row in rows) / len(rows), 4),
        "rmb_down_fraction": round(sum(integer(row, "rmb_down") for row in rows) / len(rows), 4),
        "w_down_fraction": round(sum(integer(row, "w_down") for row in rows) / len(rows), 4),
    }


def add_check(checks: list[dict], name: str, ok: bool, detail: str) -> None:
    checks.append({"name": name, "ok": bool(ok), "detail": detail})


def find_tool(explicit: str | None, name: str) -> str | None:
    candidates = [explicit] if explicit else []
    candidates.extend((shutil.which(name), f"/opt/homebrew/bin/{name}", f"/usr/local/bin/{name}"))
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return candidate
    return None


def probe_size(ffprobe: str, path: Path) -> tuple[int, int] | None:
    try:
        result = subprocess.run(
            [
                ffprobe, "-v", "error", "-select_streams", "v:0",
                "-show_entries", "stream=width,height", "-of", "csv=s=x:p=0", str(path),
            ],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        values = result.stdout.strip().split("x")
        if len(values) == 2:
            return int(values[0]), int(values[1])
    except (OSError, subprocess.SubprocessError, ValueError):
        return None
    return None


def read_gray(ffmpeg: str, path: Path) -> bytes | None:
    try:
        result = subprocess.run(
            [ffmpeg, "-hide_banner", "-loglevel", "error", "-i", str(path),
             "-vf", "format=gray", "-f", "rawvideo", "-"],
            check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
        return result.stdout
    except (OSError, subprocess.SubprocessError):
        return None


def still_path(stills_dir: Path, stage: str) -> Path:
    candidates = [stills_dir / f"{stage}.png"]
    if stage in STAGES:
        candidates.insert(0, stills_dir / f"{STAGES.index(stage) + 1:02d}_{stage}.png")
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    return candidates[-1]


def gpu_compare(ffmpeg: str | None, ffprobe: str | None, stills_dir: Path, lit: str, off: str) -> dict:
    lit_path = still_path(stills_dir, lit)
    off_path = still_path(stills_dir, off)
    result = {
        "lit": str(lit_path),
        "off": str(off_path),
        "status": "missing-still",
        "lit_mean_luma": None,
        "off_mean_luma": None,
        "mean_abs_luma": None,
        "center_mean_abs_luma": None,
        "pixels": 0,
    }
    if not lit_path.is_file() or not off_path.is_file():
        result["status"] = "missing-still"
        return result
    if not ffmpeg or not ffprobe:
        result["status"] = "ffmpeg-unavailable"
        return result
    sizes = (probe_size(ffprobe, lit_path), probe_size(ffprobe, off_path))
    if not sizes[0] or not sizes[1] or sizes[0] != sizes[1]:
        result["status"] = "size-mismatch-or-unreadable"
        return result
    lit_bytes = read_gray(ffmpeg, lit_path)
    off_bytes = read_gray(ffmpeg, off_path)
    if lit_bytes is None or off_bytes is None or len(lit_bytes) != len(off_bytes):
        result["status"] = "decode-mismatch"
        return result
    width, height = sizes[0]
    if len(lit_bytes) != width * height:
        result["status"] = "gray-buffer-mismatch"
        return result
    total_lit = sum(lit_bytes)
    total_off = sum(off_bytes)
    diff = sum(abs(a - b) for a, b in zip(lit_bytes, off_bytes))
    x0, x1 = width // 4, max(width // 4 + 1, (width * 3) // 4)
    y0, y1 = height // 4, max(height // 4 + 1, (height * 3) // 4)
    center_diff = 0
    center_count = 0
    for y in range(y0, y1):
        start = y * width + x0
        end = y * width + x1
        center_diff += sum(abs(a - b) for a, b in zip(lit_bytes[start:end], off_bytes[start:end]))
        center_count += x1 - x0
    result.update({
        "status": "ok",
        "width": width,
        "height": height,
        "pixels": width * height,
        "lit_mean_luma": round(total_lit / len(lit_bytes), 4),
        "off_mean_luma": round(total_off / len(off_bytes), 4),
        "mean_abs_luma": round(diff / len(lit_bytes), 4),
        "center_mean_abs_luma": round(center_diff / max(1, center_count), 4),
    })
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path, help="directory containing lantern_review.csv and stills/")
    parser.add_argument("--output", type=Path, help="JSON report; default <input>/lantern_analysis.json")
    parser.add_argument("--ffmpeg", help="ffmpeg executable for still comparison")
    parser.add_argument("--ffprobe", help="ffprobe executable")
    parser.add_argument("--report-only", action="store_true", help="write the report and return 0 even when quality checks fail")
    parser.add_argument(
        "--restore-old-short-schema",
        "--old-short-schema",
        dest="restore_old_short_schema",
        action="store_true",
        help="explicitly acknowledge and repair the known 36-header/33-row old capture schema; labels the source in JSON",
    )
    args = parser.parse_args(argv)

    csv_path, rows, schema_info = load_rows(args.input, args.restore_old_short_schema)
    by_stage = groups(rows)
    checks: list[dict] = []
    missing = [stage for stage in STAGES if not by_stage.get(stage)]
    add_check(checks, "all seven lantern stages present", not missing, f"missing={missing}")
    if missing:
        metrics = {stage: stage_metrics(by_stage.get(stage, [])) for stage in STAGES}
    else:
        metrics = {stage: stage_metrics(by_stage[stage]) for stage in STAGES}

    all_gaps = [grip_gap(row) for row in rows]
    all_wrist_gaps = [wrist_gap(row) for row in rows]
    grip_modes = {row.get("grip_mode", "legacy") for row in rows}
    columns = set(rows[0])
    new_grip_schema = NEW_GRIP_COLUMNS.issubset(columns)
    new_arm_schema = NEW_ARM_COLUMNS.issubset(columns)
    legacy_grip_schema = LEGACY_GRIP_COLUMNS.issubset(columns)
    all_oil = [number(row, "lantern_oil") for row in rows]
    all_visible = [integer(row, "held_light_visible") for row in rows]
    all_mesh_visible = [integer(row, "lantern_mesh_visible") for row in rows]
    all_intensity = [number(row, "held_light_intensity") for row in rows]
    lit_intensity = [
        number(row, "held_light_intensity")
        for row in rows
        if integer(row, "held_light_visible")
    ]

    if not missing:
        idle = metrics["on_idle"]
        off = metrics["f_off"]
        on_again = metrics["f_on"]
        raised = metrics["rmb_raised"]
        walked = metrics["walk_raised"]
        released = metrics["rmb_release"]
        final_off = metrics["f_off_final"]
        grip_raise_cm = raised["grip_z_median_cm"] - idle["grip_z_median_cm"]
        wrist_raise_cm = raised["wrist_z_median_cm"] - idle["wrist_z_median_cm"]
        add_check(checks, "initial checkpoint has a visible held light", idle["held_light_visible_fraction"] >= 0.90, json.dumps(idle, ensure_ascii=False))
        add_check(checks, "F off hides the held light", off["held_light_visible_fraction"] <= 0.10 and off["day_on_fraction"] <= 0.10, json.dumps(off, ensure_ascii=False))
        add_check(checks, "F on relights the held light", on_again["held_light_visible_fraction"] >= 0.90 and on_again["day_on_fraction"] >= 0.90, json.dumps(on_again, ensure_ascii=False))
        add_check(checks, "RMB hold raises the lantern", raised["day_raised_fraction"] >= 0.80 and raised["held_light_visible_fraction"] >= 0.80, json.dumps(raised, ensure_ascii=False))
        walk_active_enough = (
            walked["active_raised_samples"] > 0
            and walked["active_raised_flags_fraction"] >= 0.95
            and walked["active_raised_last_sample"]
            and walked["active_raised_travel_cm"] >= 80.0
        )
        add_check(
            checks,
            "walk_raised active window maintains W+RMB+raised >=95% and last sample=1",
            walk_active_enough,
            json.dumps(walked, ensure_ascii=False),
        )
        add_check(
            checks,
            "walk_raised GPU still is from a valid raised stage end",
            walked["gpu_stage_end_valid"]
            and walked["raw_last_grip_z_cm"] >= raised["grip_z_median_cm"] - 5.0
            and walked["held_light_visible_fraction"] >= 0.80,
            f"raw_last_flags=({walked['raw_last_w_down']},{walked['raw_last_rmb_down']},{walked['raw_last_day_raised']}) "
            f"raw_last_grip_z={walked['raw_last_grip_z_cm']:.3f} raised_grip_median={raised['grip_z_median_cm']:.3f}",
        )
        add_check(checks, "RMB release lowers without extinguishing", released["day_raised_fraction"] <= 0.10 and released["held_light_visible_fraction"] >= 0.80, json.dumps(released, ensure_ascii=False))
        add_check(checks, "final F extinguishes the held light", final_off["held_light_visible_fraction"] <= 0.10 and final_off["day_on_fraction"] <= 0.10, json.dumps(final_off, ensure_ascii=False))
        add_check(
            checks,
            "raised grip stays within the narrow hand-to-handle envelope",
            raised["grip_gap_max_cm"] <= 12.0 and raised["grip_gap_median_cm"] <= 8.0,
            f"max_cm={raised['grip_gap_max_cm']:.3f}, median_cm={raised['grip_gap_median_cm']:.3f}; threshold=max<=12, median<=8",
        )
        add_check(
            checks,
            "raised hand height is measurably above idle",
            grip_raise_cm >= 8.0,
            f"idle_grip_z_cm={idle['grip_z_median_cm']:.3f}, raised_grip_z_cm={raised['grip_z_median_cm']:.3f}, delta_cm={grip_raise_cm:.3f}; threshold>=8",
        )
        add_check(
            checks,
            "oil burns during the raised hold and walk",
            raised["oil_end"] < on_again["oil_end"] and walked["oil_end"] < raised["oil_end"],
            f"on_again={on_again['oil_end']:.4f}, raised={raised['oil_end']:.4f}, walked={walked['oil_end']:.4f}",
        )
    if new_grip_schema:
        formula_ok = all(mode == "wristmiddle1_lerp_0.75_minus_1cm_z" for mode in grip_modes)
        add_check(checks, "grip uses wrist-to-RightHandMiddle1 formula", formula_ok, f"grip_modes={sorted(grip_modes)}")
    else:
        add_check(checks, "legacy wrist-to-handle comparison is available", bool(all_wrist_gaps), f"legacy_grip_modes={sorted(grip_modes)}")
    add_check(checks, "grip gap max is reported", all_gaps and max(all_gaps) >= 0.0, f"max_cm={max(all_gaps, default=0.0):.3f}, median_cm={median(all_gaps):.3f}")
    add_check(checks, "wrist-to-handle gap is retained for old-project comparison", all_wrist_gaps and max(all_wrist_gaps) >= 0.0, f"max_cm={max(all_wrist_gaps, default=0.0):.3f}, median_cm={median(all_wrist_gaps):.3f}")
    add_check(checks, "actual HeldLantern was visible in lit samples", any(all_visible), f"visible_samples={sum(all_visible)}/{len(all_visible)}")
    add_check(checks, "actual lantern mesh was visible in samples", any(all_mesh_visible), f"visible_samples={sum(all_mesh_visible)}/{len(all_mesh_visible)}")
    add_check(checks, "oil telemetry is present", bool(all_oil) and max(all_oil, default=0.0) > 0.0, f"oil_start={all_oil[0] if all_oil else 0.0:.4f}, oil_end={all_oil[-1] if all_oil else 0.0:.4f}")
    lit_intensity_span = max(lit_intensity, default=0.0) - min(lit_intensity, default=0.0)
    add_check(checks, "actual lit-light flicker is observable", lit_intensity_span >= 0.5, f"lit_intensity_peak_to_peak={lit_intensity_span:.4f}")

    ffmpeg = find_tool(args.ffmpeg, "ffmpeg")
    ffprobe = find_tool(args.ffprobe, "ffprobe")
    stills_dir = args.input if args.input.is_dir() else csv_path.parent
    stills_dir = stills_dir / "stills"
    comparisons = [gpu_compare(ffmpeg, ffprobe, stills_dir, lit, off) for lit, off in STILL_PAIRS]
    add_check(checks, "GPU lit/off stills are present", all(item["status"] != "missing-still" for item in comparisons), json.dumps(comparisons, ensure_ascii=False))
    add_check(
        checks,
        "GPU lit/off stills show a visible luma difference",
        all(item["status"] == "ok" and (item.get("mean_abs_luma") or 0.0) >= 1.0 for item in comparisons),
        json.dumps(comparisons, ensure_ascii=False),
    )

    report = {
        "schema": 1,
        "source_csv": str(csv_path),
        "input_schema": schema_info,
        "contract": {
            "input": "normal PlayerController RMB press/hold/release, F, and W",
            "state": "temporary checkpoint only; no runtime pose/bone/light injection",
            "grip": "Lerp(real RightHand wrist, RightHandMiddle1, 0.75) - 1 cm Z vs WatchmanLantern top handle; wrist-to-handle retained for legacy comparison",
            "light": "actual Pawn HeldLantern component plus diagnostic WatchmanLanternLight telemetry",
            "gpu": "lit/off PNG luma comparison via ffmpeg raw gray frames",
        },
        "stages": metrics,
        "wrist_bend": {
            "status": "available" if FOREARM_COLUMNS.issubset(columns) else "unavailable",
            "reason": (
                "CSV contains real forearm/wrist/middle-grip points; middle is recovered from the measured grip formula"
                if FOREARM_COLUMNS.issubset(columns)
                else "current CSV has shoulder/wrist/middle but no RightForeArm world point; no angle is fabricated"
            ),
            "required_points": ["RightForeArm", "RightHand wrist", "RightHandMiddle1"],
            "by_stage": {
                stage: metrics.get(stage, {}).get("wrist_bend_median_deg")
                for stage in STAGES
                if metrics.get(stage, {}).get("wrist_bend_median_deg") is not None
            },
        },
        "arm_heights": {
            "schema": "shoulder_wrist" if new_arm_schema else "legacy-missing",
            "idle_shoulder_height_cm": round(metrics.get("on_idle", {}).get("shoulder_height_median_cm", 0.0), 3),
            "raised_shoulder_height_cm": round(metrics.get("rmb_raised", {}).get("shoulder_height_median_cm", 0.0), 3),
            "raised_shoulder_delta_cm": round(
                metrics.get("rmb_raised", {}).get("shoulder_height_median_cm", 0.0)
                - metrics.get("on_idle", {}).get("shoulder_height_median_cm", 0.0),
                3,
            ),
            "idle_wrist_height_cm": round(metrics.get("on_idle", {}).get("wrist_height_median_cm", 0.0), 3),
            "raised_wrist_height_cm": round(metrics.get("rmb_raised", {}).get("wrist_height_median_cm", 0.0), 3),
            "raised_wrist_delta_cm": round(
                metrics.get("rmb_raised", {}).get("wrist_height_median_cm", 0.0)
                - metrics.get("on_idle", {}).get("wrist_height_median_cm", 0.0),
                3,
            ),
        },
        "grip": {
            "schema": "wristmiddle1" if new_grip_schema else ("legacy" if legacy_grip_schema else "core-only"),
            "grip_modes": sorted(grip_modes),
            "max_cm": round(max(all_gaps, default=0.0), 3),
            "median_cm": round(median(all_gaps), 3),
            "p95_cm": round(p95(all_gaps), 3),
            "wrist_to_handle_max_cm": round(max(all_wrist_gaps, default=0.0), 3),
            "wrist_to_handle_median_cm": round(median(all_wrist_gaps), 3),
            "idle_grip_z_cm": round(metrics.get("on_idle", {}).get("grip_z_median_cm", 0.0), 3),
            "raised_grip_z_cm": round(metrics.get("rmb_raised", {}).get("grip_z_median_cm", 0.0), 3),
            "raised_grip_delta_cm": round(
                metrics.get("rmb_raised", {}).get("grip_z_median_cm", 0.0)
                - metrics.get("on_idle", {}).get("grip_z_median_cm", 0.0),
                3,
            ),
            "idle_wrist_z_cm": round(metrics.get("on_idle", {}).get("wrist_z_median_cm", 0.0), 3),
            "raised_wrist_z_cm": round(metrics.get("rmb_raised", {}).get("wrist_z_median_cm", 0.0), 3),
            "raised_wrist_delta_cm": round(
                metrics.get("rmb_raised", {}).get("wrist_z_median_cm", 0.0)
                - metrics.get("on_idle", {}).get("wrist_z_median_cm", 0.0),
                3,
            ),
        },
        "light": {
            "visible_samples": sum(all_visible),
            "total_samples": len(all_visible),
            "mesh_visible_samples": sum(all_mesh_visible),
            "intensity_min": round(min(lit_intensity, default=0.0), 4),
            "intensity_max": round(max(lit_intensity, default=0.0), 4),
            "lit_intensity_peak_to_peak": round(lit_intensity_span, 4),
        },
        "gpu_comparisons": comparisons,
        "checks": checks,
    }
    output = args.output or ((args.input if args.input.is_dir() else csv_path.parent) / "lantern_analysis.json")
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    failed = [check for check in checks if not check["ok"]]
    summary = {
        "csv": str(csv_path),
        "input_schema": schema_info["source"],
        "analysis": str(output),
        "checks": len(checks),
        "failed": len(failed),
        "grip_max_cm": report["grip"]["max_cm"],
        "grip_median_cm": report["grip"]["median_cm"],
        "grip_raise_cm": report["grip"]["raised_grip_delta_cm"],
        "wrist_to_handle_max_cm": report["grip"]["wrist_to_handle_max_cm"],
        "shoulder_height_schema": report["arm_heights"]["schema"],
        "held_light_visible_samples": report["light"]["visible_samples"],
        "failed_checks": [check["name"] for check in failed],
    }
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    return 0 if args.report_only else (1 if failed else 0)


if __name__ == "__main__":
    sys.exit(main())
