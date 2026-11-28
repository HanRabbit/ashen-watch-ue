#!/usr/bin/env python3
"""Make a deterministic offline A/B review film from MotionReview PNGs + CSV.

The edit is intentionally telemetry-driven, not action-filtered. Every CSV
sample on the union timeline gets one output frame. If a side has no PNG for
that sample, the previous good PNG is held and the HUD says exactly why. This
keeps 180-degree turns, reversals, hard stops and foot-settle transitions from
being silently removed from the review.

Only Python's standard library and ffmpeg are required. The repository's UE
fixtures are read-only inputs; this script never starts UE, and it never edits
a source replay directory.
"""
from __future__ import annotations

import argparse
import csv
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Sequence

STAGE_ORDER = (
    "idle",
    "walk",
    "sprint",
    "stop",
    "strafe",
    "back",
    "settle",
    "turn180",
    "walk_after_turn",
    "diag_forward_right",
    "diag_stop",
)

STAGE_MEANING = {
    "idle": "NO INPUT / IDLE",
    "walk": "W / WALK",
    "sprint": "W+SHIFT / WALK->RUN",
    "stop": "RELEASE / HARD STOP + FOOT SETTLE",
    "strafe": "D / STRAFE RIGHT",
    "back": "S / REVERSE BACKWARD",
    "settle": "NO INPUT / FOOT SETTLE",
    "turn180": "AIM +180 DEG / STATIONARY TURN",
    "walk_after_turn": "W / WALK ON NEW FACING",
    "diag_forward_right": "W+D / DIAGONAL FORWARD-RIGHT",
    "diag_stop": "RELEASE / DIAGONAL HARD STOP + FOOT SETTLE",
}
STAGE_KEY = {
    "idle": "NONE",
    "walk": "W",
    "sprint": "W+SHIFT",
    "stop": "RELEASE",
    "strafe": "D",
    "back": "S",
    "settle": "RELEASE",
    "turn180": "AIM SCRIPT +180 (NO MOVE KEY)",
    "walk_after_turn": "W",
    "diag_forward_right": "W+D",
    "diag_stop": "RELEASE",
}
GAIT_NAMES = {0: "IDLE", 1: "WALK", 2: "JOG", 3: "SPRINT"}

# A deliberately tiny embedded 5x7 font. This avoids Pillow, system fonts,
# drawtext/ass/subtitles, and any host-specific text rendering dependency.
GLYPHS = {
    " ": ("00000", "00000", "00000", "00000", "00000", "00000", "00000"),
    "?": ("01110", "10001", "00001", "00010", "00100", "00000", "00100"),
    "!": ("00100", "00100", "00100", "00100", "00100", "00000", "00100"),
    ".": ("00000", "00000", "00000", "00000", "00000", "00110", "00110"),
    ",": ("00000", "00000", "00000", "00000", "00110", "00110", "00100"),
    ":": ("00000", "00110", "00110", "00000", "00110", "00110", "00000"),
    ";": ("00000", "00110", "00110", "00000", "00110", "00110", "00100"),
    "+": ("00000", "00100", "00100", "11111", "00100", "00100", "00000"),
    "-": ("00000", "00000", "00000", "11111", "00000", "00000", "00000"),
    "_": ("00000", "00000", "00000", "00000", "00000", "00000", "11111"),
    "/": ("00001", "00010", "00010", "00100", "01000", "01000", "10000"),
    "(": ("00010", "00100", "01000", "01000", "01000", "00100", "00010"),
    ")": ("01000", "00100", "00010", "00010", "00010", "00100", "01000"),
    "[": ("00110", "00100", "00100", "00100", "00100", "00100", "00110"),
    "]": ("01100", "00100", "00100", "00100", "00100", "00100", "01100"),
    "|": ("00100", "00100", "00100", "00100", "00100", "00100", "00100"),
    "=": ("00000", "11111", "00000", "11111", "00000", "00000", "00000"),
    ">": ("01000", "00100", "00010", "00001", "00010", "00100", "01000"),
    "<": ("00010", "00100", "01000", "10000", "01000", "00100", "00010"),
    "#": ("01010", "11111", "01010", "01010", "11111", "01010", "00000"),
    "%": ("11001", "11010", "00100", "01000", "10110", "00110", "00000"),
    "\"": ("01010", "01010", "00000", "00000", "00000", "00000", "00000"),
    "'": ("00100", "00100", "00000", "00000", "00000", "00000", "00000"),
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "C": ("01111", "10000", "10000", "10000", "10000", "10000", "01111"),
    "D": ("11110", "10001", "10001", "10001", "10001", "10001", "11110"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "G": ("01111", "10000", "10000", "10111", "10001", "10001", "01111"),
    "H": ("10001", "10001", "10001", "11111", "10001", "10001", "10001"),
    "I": ("11111", "00100", "00100", "00100", "00100", "00100", "11111"),
    "J": ("00111", "00010", "00010", "00010", "00010", "10010", "01100"),
    "K": ("10001", "10010", "10100", "11000", "10100", "10010", "10001"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "Q": ("01110", "10001", "10001", "10001", "10101", "10010", "01101"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "U": ("10001", "10001", "10001", "10001", "10001", "10001", "01110"),
    "V": ("10001", "10001", "10001", "10001", "10001", "01010", "00100"),
    "W": ("10001", "10001", "10001", "10101", "10101", "11011", "10001"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
    "0": ("01110", "10001", "10011", "10101", "11001", "10001", "01110"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00010", "00100", "01000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("00010", "00110", "01010", "10010", "11111", "00010", "00010"),
    "5": ("11111", "10000", "10000", "11110", "00001", "00001", "11110"),
    "6": ("01110", "10000", "10000", "11110", "10001", "10001", "01110"),
    "7": ("11111", "00001", "00010", "00100", "01000", "01000", "01000"),
    "8": ("01110", "10001", "10001", "01110", "10001", "10001", "01110"),
    "9": ("01110", "10001", "10001", "01111", "00001", "00001", "01110"),
}

TOP_BAR = 108
TEXT_WHITE = (238, 242, 246, 255)
TEXT_MUTED = (174, 185, 195, 255)
TEXT_BLUE = (116, 190, 255, 255)
TEXT_ORANGE = (255, 187, 92, 255)
TEXT_GREEN = (121, 232, 157, 255)
TEXT_RED = (255, 108, 108, 255)
TEXT_YELLOW = (255, 225, 111, 255)
BAR = (6, 10, 15, 218)


@dataclass
class FilmEntry:
    key: tuple[str, int]
    stage: str
    csv_frame: int
    film_frame: int
    time: float
    image: Path
    image_exists: bool


@dataclass
class SideData:
    root: Path
    motion_path: Path
    rows: list[dict[str, str]]
    row_by_key: dict[tuple[str, int], dict[str, str]]
    film_path: Path
    entries: list[FilmEntry]
    film_by_key: dict[tuple[str, int], FilmEntry]
    first_csv_frame: int | None
    first_image_csv_frame: int | None
    stage_first: dict[str, dict[str, str]]
    stage_pngs: list[Path]
    frame_pngs: list[Path]
    duplicate_film_keys: list[tuple[str, int]]


@dataclass
class TimelineItem:
    key: tuple[str, int]
    stage: str
    frame: int
    time: float
    before_row: dict[str, str] | None
    after_row: dict[str, str] | None
    stage_index: int
    stage_total: int


@dataclass
class SideSelection:
    image: Path | None
    status: str
    status_short: str
    exact: bool
    film_frame: int | None
    csv_frame: int | None
    hold_count: int
    source_time: float | None
    row: dict[str, str] | None


@dataclass
class SelectedItem:
    item: TimelineItem
    before: SideSelection
    after: SideSelection


def number(row: dict[str, str] | None, key: str, default: float = 0.0) -> float:
    if not row:
        return default
    value = row.get(key)
    if value is None or value == "":
        return default
    try:
        return float(value)
    except (TypeError, ValueError):
        return default


def integer(row: dict[str, str] | None, key: str, default: int = 0) -> int:
    return int(round(number(row, key, float(default))))


def normalize_degrees(value: float) -> float:
    return (value + 180.0) % 360.0 - 180.0


def norm_delta(a: float, b: float) -> float:
    return normalize_degrees(a - b)


def fmt(value: float, digits: int = 2) -> str:
    return f"{value:+.{digits}f}" if digits else f"{value:+.0f}"


def fmt_unsigned(value: float, digits: int = 2) -> str:
    return f"{value:.{digits}f}"


def replay_root(path: Path) -> Path:
    path = path.expanduser().resolve()
    if path.is_dir():
        return path
    if path.name == "index.csv" and path.parent.name == "film":
        return path.parent.parent
    return path.parent


def find_motion_csv(root: Path) -> Path:
    for name in ("motion_review.csv", "motion.csv"):
        candidate = root / name
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(
        f"no motion_review.csv or motion.csv under {root}; pass a replay output directory"
    )


def load_motion(root: Path) -> tuple[Path, list[dict[str, str]], dict[tuple[str, int], dict[str, str]]]:
    path = find_motion_csv(root)
    with path.open(newline="", encoding="utf-8-sig") as handle:
        rows = list(csv.DictReader(handle))
    if not rows:
        raise ValueError(f"empty motion CSV: {path}")
    by_key: dict[tuple[str, int], dict[str, str]] = {}
    for index, row in enumerate(rows):
        stage = (row.get("stage") or "").strip()
        if not stage:
            raise ValueError(f"{path}: row {index + 2} has no stage")
        if row.get("frame") in (None, ""):
            raise ValueError(f"{path}: row {index + 2} has no frame")
        key = (stage, integer(row, "frame"))
        if key in by_key:
            raise ValueError(f"{path}: duplicate stage/frame key {key}")
        by_key[key] = row
    return path, rows, by_key


def image_candidates(root: Path, film_frame: int) -> Sequence[Path]:
    base = root / "film" / "frames"
    return (
        base / f"{film_frame:04d}.png",
        base / f"{film_frame:05d}.png",
        base / f"{film_frame:06d}.png",
        base / f"{film_frame}.png",
    )


def load_film(root: Path) -> tuple[
    Path,
    list[FilmEntry],
    dict[tuple[str, int], FilmEntry],
    int | None,
    int | None,
    list[tuple[str, int]],
]:
    path = root / "film" / "index.csv"
    if not path.is_file():
        raise FileNotFoundError(
            f"missing {path}; A/B alignment needs film/index.csv (stage + csv_frame)"
        )
    with path.open(newline="", encoding="utf-8-sig") as handle:
        raw_rows = list(csv.DictReader(handle))
    entries: list[FilmEntry] = []
    by_key: dict[tuple[str, int], FilmEntry] = {}
    duplicates: list[tuple[str, int]] = []
    for line, raw in enumerate(raw_rows, start=2):
        stage = (raw.get("stage") or "").strip()
        if not stage or raw.get("csv_frame") in (None, ""):
            raise ValueError(f"{path}: row {line} lacks stage/csv_frame")
        try:
            csv_frame = int(float(raw["csv_frame"]))
            film_frame = int(float(raw.get("film_frame", "0")))
        except (TypeError, ValueError) as exc:
            raise ValueError(f"{path}: row {line} has invalid frame fields") from exc
        image_value = raw.get("image") or raw.get("png") or raw.get("film_path")
        if image_value:
            candidate = Path(image_value)
            image = candidate if candidate.is_absolute() else root / candidate
        else:
            candidates = image_candidates(root, film_frame)
            image = next((candidate for candidate in candidates if candidate.is_file()), candidates[0])
        entry = FilmEntry(
            key=(stage, csv_frame),
            stage=stage,
            csv_frame=csv_frame,
            film_frame=film_frame,
            time=number(raw, "time"),
            image=image,
            image_exists=image.is_file(),
        )
        if entry.key in by_key:
            duplicates.append(entry.key)
        by_key[entry.key] = entry
        entries.append(entry)
    first_csv = min((entry.csv_frame for entry in entries), default=None)
    first_image = min((entry.csv_frame for entry in entries if entry.image_exists), default=None)
    return path, entries, by_key, first_csv, first_image, duplicates


def load_side(path: Path) -> SideData:
    root = replay_root(path)
    motion_path, rows, by_key = load_motion(root)
    film_path, entries, film_by_key, first_csv, first_image, duplicates = load_film(root)
    stage_first: dict[str, dict[str, str]] = {}
    for row in rows:
        stage_first.setdefault((row.get("stage") or "").strip(), row)
    frame_dir = root / "film" / "frames"
    frame_pngs = sorted(frame_dir.glob("*.png")) if frame_dir.is_dir() else []
    stages_dir = root / "film" / "stages"
    stage_pngs = sorted(stages_dir.glob("*.png")) if stages_dir.is_dir() else []
    return SideData(
        root=root,
        motion_path=motion_path,
        rows=rows,
        row_by_key=by_key,
        film_path=film_path,
        entries=entries,
        film_by_key=film_by_key,
        first_csv_frame=first_csv,
        first_image_csv_frame=first_image,
        stage_first=stage_first,
        stage_pngs=stage_pngs,
        frame_pngs=frame_pngs,
        duplicate_film_keys=duplicates,
    )


def frame_sort_value(row: dict[str, str] | None) -> float:
    return number(row, "time", 0.0)


def make_master(
    before: SideData,
    after: SideData,
    start: int,
    limit: int | None,
) -> tuple[list[TimelineItem], dict]:
    keys = set(before.row_by_key) | set(after.row_by_key)
    stages = [stage for stage in STAGE_ORDER if any(key[0] == stage for key in keys)]
    unknown = sorted({key[0] for key in keys} - set(stages))
    ordered_stages = stages + unknown
    stage_rank = {stage: index for index, stage in enumerate(ordered_stages)}
    ordered_keys = sorted(
        keys,
        key=lambda key: (
            stage_rank.get(key[0], len(ordered_stages)),
            key[1],
            min(
                frame_sort_value(before.row_by_key.get(key)),
                frame_sort_value(after.row_by_key.get(key)),
            ),
        ),
    )
    common = [key for key in ordered_keys if key in before.row_by_key and key in after.row_by_key]
    only_before = [key for key in ordered_keys if key in before.row_by_key and key not in after.row_by_key]
    only_after = [key for key in ordered_keys if key in after.row_by_key and key not in before.row_by_key]
    all_items: list[TimelineItem] = []
    for key in ordered_keys:
        b = before.row_by_key.get(key)
        a = after.row_by_key.get(key)
        base = a or b
        assert base is not None
        stage = key[0]
        all_items.append(
            TimelineItem(
                key=key,
                stage=stage,
                frame=key[1],
                time=number(base, "time"),
                before_row=b,
                after_row=a,
                stage_index=stage_rank.get(stage, len(ordered_stages)) + 1,
                stage_total=len(ordered_stages),
            )
        )
    start = max(0, min(start, len(all_items)))
    end = len(all_items) if limit is None else min(len(all_items), start + max(0, limit))
    chosen = all_items[start:end]
    alignment = {
        "ordered_stages": ordered_stages,
        "common_stage_frame_keys": len(common),
        "only_before_stage_frame_keys": len(only_before),
        "only_after_stage_frame_keys": len(only_after),
        "total_stage_frame_keys": len(ordered_keys),
        "render_start_master_index": start,
        "render_end_master_index_exclusive": end,
        "render_frames": len(chosen),
        "total_master_frames": len(all_items),
        "only_before_examples": [f"{stage}:{frame}" for stage, frame in only_before[:24]],
        "only_after_examples": [f"{stage}:{frame}" for stage, frame in only_after[:24]],
    }
    return chosen, alignment


def select_side(side: SideData, timeline: list[TimelineItem]) -> list[SideSelection]:
    """Select every master row, carrying the last actual PNG through gaps.

    The full timeline is walked even when the renderer is limited to a window,
    so a diagnostic window still knows which image was last seen. It never uses
    film/stages as a substitute for a missing continuous frame.
    """
    result: list[SideSelection] = []
    last_image: Path | None = None
    last_film_frame: int | None = None
    last_csv_frame: int | None = None
    seen_film = False
    hold_count = 0
    for item in timeline:
        row = side.row_by_key.get(item.key)
        entry = side.film_by_key.get(item.key)
        if row is None:
            hold_count += 1 if seen_film else 0
            result.append(
                SideSelection(
                    image=last_image,
                    status="NO CSV ROW / HOLD LAST GOOD" if last_image else "NO CSV ROW / NO IMAGE",
                    status_short="NO_CSV_ROW",
                    exact=False,
                    film_frame=last_film_frame,
                    csv_frame=last_csv_frame,
                    hold_count=hold_count,
                    source_time=None,
                    row=None,
                )
            )
            continue

        if entry is None:
            if side.first_csv_frame is None:
                result.append(
                    SideSelection(
                        image=last_image,
                        status="NO FILM INDEX / NO IMAGE" if last_image is None else "NO FILM INDEX / HOLD LAST GOOD",
                        status_short="NO_FILM_INDEX",
                        exact=False,
                        film_frame=last_film_frame,
                        csv_frame=last_csv_frame,
                        hold_count=hold_count,
                        source_time=None,
                        row=row,
                    )
                )
                continue
            if not seen_film and item.frame < side.first_csv_frame:
                result.append(
                    SideSelection(
                        image=None,
                        status=f"PRE-ROLL / FIRST INDEX CSV {side.first_csv_frame}",
                        status_short="PRE_ROLL",
                        exact=False,
                        film_frame=None,
                        csv_frame=None,
                        hold_count=0,
                        source_time=None,
                        row=row,
                    )
                )
                continue
            hold_count += 1
            result.append(
                SideSelection(
                    image=last_image,
                    status=(
                        f"HOLD +{hold_count} / NO FILM FRAME AT CSV {item.frame}"
                        if last_image
                        else f"NO IMAGE / NO FILM FRAME AT CSV {item.frame}"
                    ),
                    status_short="HOLD",
                    exact=False,
                    film_frame=last_film_frame,
                    csv_frame=last_csv_frame,
                    hold_count=hold_count,
                    source_time=None,
                    row=row,
                )
            )
            continue

        seen_film = True
        if entry.image_exists:
            last_image = entry.image
            last_film_frame = entry.film_frame
            last_csv_frame = entry.csv_frame
            hold_count = 0
            result.append(
                SideSelection(
                    image=entry.image,
                    status=f"EXACT FILM {entry.film_frame:04d} / CSV {entry.csv_frame}",
                    status_short="EXACT",
                    exact=True,
                    film_frame=entry.film_frame,
                    csv_frame=entry.csv_frame,
                    hold_count=0,
                    source_time=entry.time,
                    row=row,
                )
            )
        else:
            hold_count += 1
            result.append(
                SideSelection(
                    image=last_image,
                    status=(
                        f"HOLD +{hold_count} / PNG MISSING FOR FILM {entry.film_frame:04d}"
                        if last_image
                        else f"MISSING PNG / FILM {entry.film_frame:04d}"
                    ),
                    status_short="MISSING_PNG",
                    exact=False,
                    film_frame=last_film_frame,
                    csv_frame=last_csv_frame,
                    hold_count=hold_count,
                    source_time=entry.time,
                    row=row,
                )
            )
    return result




def stage_delta(side: SideData, row: dict[str, str] | None, stage: str, key: str) -> float:
    if not row:
        return 0.0
    first = side.stage_first.get(stage)
    if not first:
        return 0.0
    return norm_delta(number(row, key), number(first, key))


def command_text(row: dict[str, str] | None) -> str:
    if not row:
        return "NO ROW"
    keys: list[str] = []
    forward = integer(row, "cmd_forward")
    strafe = integer(row, "cmd_strafe")
    if forward > 0:
        keys.append("W")
    elif forward < 0:
        keys.append("S")
    if strafe > 0:
        keys.append("D")
    elif strafe < 0:
        keys.append("A")
    if integer(row, "cmd_sprint"):
        keys.append("SHIFT")
    return "+".join(keys) if keys else "NONE"


def gait_name(row: dict[str, str] | None) -> str:
    value = integer(row, "gait")
    return GAIT_NAMES.get(value, f"GAIT{value}")


def side_metric_text(row: dict[str, str] | None, label: str, family: str) -> str:
    if not row:
        return f"{label}=NO ROW"
    if family == "speed":
        return (
            f"{label} P={fmt_unsigned(number(row, 'path_speed_mps'))} "
            f"F={fmt(number(row, 'forward_speed_mps'))} "
            f"R={fmt(number(row, 'right_speed_mps'))} "
            f"M={fmt_unsigned(number(row, 'measured_speed_mps'))} "
            f"{gait_name(row)}"
        )
    if family == "yaw":
        return (
            f"{label} A={fmt(number(row, 'actor_yaw_deg'), 1)} "
            f"MW={fmt(number(row, 'mesh_world_yaw_deg'), 1)} "
            f"MA={fmt(number(row, 'mesh_axis_yaw_deg'), 1)} "
            f"AIM={fmt(number(row, 'control_yaw_deg'), 1)} "
            f"RES={fmt(number(row, 'mesh_axis_to_actor_deg'), 1)}"
        )
    if family == "feet":
        return (
            f"{label} L/R={integer(row, 'left_planted')}/{integer(row, 'right_planted')} "
            f"PLANTS={integer(row, 'left_plants')}/{integer(row, 'right_plants')}"
        )
    return f"{label}=?"


def draw_hud(
    width: int,
    height: int,
    item: TimelineItem,
    before_sel: SideSelection,
    after_sel: SideSelection,
    before: SideData,
    after: SideData,
    hud_mode: str,
    warmup_frames: int,
    fps: int,
    windowed: bool,
    label_before: str,
    label_after: str,
) -> bytes:
    panel_width = width // 2
    stage_meaning = STAGE_MEANING.get(item.stage, f"CUSTOM STAGE {item.stage}")
    stage_key = STAGE_KEY.get(item.stage, "CSV-DRIVEN")

    if hud_mode in ("none", "input"):
        bottom_height = 78
    elif hud_mode == "speed":
        bottom_height = 104
    elif hud_mode == "yaw":
        bottom_height = 104
    elif hud_mode == "feet":
        bottom_height = 104
    else:
        bottom_height = 180
    bottom_y = height - bottom_height

    canvas = Canvas(width, height)
    canvas.rect(0, 0, width, TOP_BAR, BAR)
    canvas.rect(0, bottom_y, width, bottom_height, BAR)
    canvas.rect(panel_width - 1, 0, 2, height, (255, 255, 255, 110))
    canvas.rect(panel_width - 1, bottom_y, 2, bottom_height, (255, 255, 255, 60))

    # Top banner: the contract is visible in every rendered frame, including
    # diagnostic windows that start later than the first CSV sample.
    left_x = 16
    right_x = panel_width + 16
    scope = "DIAGNOSTIC WINDOW" if windowed else "FULL TIMELINE / NO ACTION TRIM"
    canvas.text(left_x, 9, f"A/B REAL INPUT | {fps} HZ | SAME (STAGE,CSV FRAME) | {scope}", 2, TEXT_WHITE)
    canvas.text(
        left_x,
        33,
        f"GLOBAL WARMUP {warmup_frames}F AFTER CAMERA | PRE-ROLL IS LABELED, NOT CROPPED | MISSING PNG = HOLD",
        2,
        TEXT_MUTED,
    )
    before_color = TEXT_BLUE if before_sel.exact else (TEXT_YELLOW if before_sel.status_short == "PRE_ROLL" else TEXT_RED)
    after_color = TEXT_ORANGE if after_sel.exact else (TEXT_YELLOW if after_sel.status_short == "PRE_ROLL" else TEXT_RED)
    before_label = (
        f"{label_before} | {item.stage} CSV {item.frame} | {before_sel.status}"
    )
    after_label = (
        f"{label_after} | {item.stage} CSV {item.frame} | {after_sel.status}"
    )
    canvas.text_fit(left_x, 73, before_label, 2, before_color, panel_width - 28)
    canvas.text_fit(right_x, 73, after_label, 2, after_color, panel_width - 28)

    # Per-side warning badges are deliberately conspicuous. HOLD is a factual
    # timeline state, not an invitation to substitute a stage keyframe.
    badge_y = TOP_BAR + 12
    if before_sel.status_short != "EXACT":
        badge_color = (90, 22, 22, 225) if before_sel.status_short in {"HOLD", "MISSING_PNG"} else (70, 58, 20, 225)
        canvas.rect(left_x, badge_y, min(650, panel_width - 32), 30, badge_color)
        canvas.text(left_x + 10, badge_y + 8, f"{before_sel.status_short} {before_sel.status}", 1, TEXT_WHITE)
    if after_sel.status_short != "EXACT":
        badge_color = (90, 22, 22, 225) if after_sel.status_short in {"HOLD", "MISSING_PNG"} else (70, 58, 20, 225)
        canvas.rect(right_x, badge_y, min(650, panel_width - 32), 30, badge_color)
        canvas.text(right_x + 10, badge_y + 8, f"{after_sel.status_short} {after_sel.status}", 1, TEXT_WHITE)

    stage_line = (
        f"STAGE {item.stage_index:02d}/{item.stage_total:02d} {item.stage.upper()} | "
        f"{stage_meaning} | REAL KEY: {stage_key} | T={item.time:.2f}s"
    )
    canvas.text_fit(left_x, bottom_y + 9, stage_line, 2, TEXT_WHITE, width - 28)

    input_line = (
        f"INPUT OLD {command_text(item.before_row)} | NEW {command_text(item.after_row)} | "
        "REAL INPUT: APlayerController::InputKey"
    )
    speed_line = "SPEED " + side_metric_text(item.before_row, "OLD", "speed") + " | " + side_metric_text(item.after_row, "NEW", "speed")
    yaw_line = "YAW " + side_metric_text(item.before_row, "OLD", "yaw") + " | " + side_metric_text(item.after_row, "NEW", "yaw")
    if item.stage == "turn180":
        yaw_line += (
            f" | TURN DELTA MESH OLD={fmt(stage_delta(before, item.before_row, item.stage, 'mesh_axis_yaw_deg'), 1)}"
            f" NEW={fmt(stage_delta(after, item.after_row, item.stage, 'mesh_axis_yaw_deg'), 1)}"
        )
    feet_line = "FEET " + side_metric_text(item.before_row, "OLD", "feet") + " | " + side_metric_text(item.after_row, "NEW", "feet")
    feet_coords = " ".join(
        part for part in (
            (
                "OLD LFOOT="
                f"{fmt_unsigned(number(item.before_row, 'left_foot_x'), 1)},"
                f"{fmt_unsigned(number(item.before_row, 'left_foot_y'), 1)},"
                f"{fmt_unsigned(number(item.before_row, 'left_foot_z'), 1)}"
                if item.before_row else ""
            ),
            (
                "NEW LFOOT="
                f"{fmt_unsigned(number(item.after_row, 'left_foot_x'), 1)},"
                f"{fmt_unsigned(number(item.after_row, 'left_foot_y'), 1)},"
                f"{fmt_unsigned(number(item.after_row, 'left_foot_z'), 1)}"
                if item.after_row else ""
            ),
            (
                "OLD RFOOT="
                f"{fmt_unsigned(number(item.before_row, 'right_foot_x'), 1)},"
                f"{fmt_unsigned(number(item.before_row, 'right_foot_y'), 1)},"
                f"{fmt_unsigned(number(item.before_row, 'right_foot_z'), 1)}"
                if item.before_row else ""
            ),
            (
                "NEW RFOOT="
                f"{fmt_unsigned(number(item.after_row, 'right_foot_x'), 1)},"
                f"{fmt_unsigned(number(item.after_row, 'right_foot_y'), 1)},"
                f"{fmt_unsigned(number(item.after_row, 'right_foot_z'), 1)}"
                if item.after_row else ""
            ),
        ) if part
    )
    line_y = bottom_y + 35
    if hud_mode in ("input", "all"):
        canvas.text_fit(left_x, line_y, input_line, 2, TEXT_GREEN, width - 28)
        line_y += 18
    if hud_mode in ("speed", "all"):
        canvas.text_fit(left_x, line_y, speed_line, 2, TEXT_GREEN, width - 28)
        line_y += 18
    if hud_mode in ("yaw", "all"):
        canvas.text_fit(left_x, line_y, yaw_line, 2, TEXT_BLUE, width - 28)
        line_y += 18
    if hud_mode in ("feet", "all"):
        canvas.text_fit(left_x, line_y, feet_line, 2, TEXT_YELLOW, width - 28)
        line_y += 18
        if hud_mode == "feet":
            canvas.text_fit(left_x, line_y, feet_coords, 2, TEXT_MUTED, width - 28)
    if hud_mode == "all":
        canvas.text_fit(left_x, line_y, feet_coords, 2, TEXT_MUTED, width - 28)
    return canvas.rgba()


def draw_placeholder(width: int, height: int, text: str = "NO IMAGE\nPRE-ROLL / HOLD") -> bytes:
    canvas = Canvas(width, height, fill=(8, 12, 16, 255))
    # Subtle grid makes a missing side unmistakably different from a dark shot.
    for x in range(0, width, 32):
        canvas.rect(x, 0, 1, height, (25, 35, 42, 255))
    for y in range(0, height, 32):
        canvas.rect(0, y, width, 1, (25, 35, 42, 255))
    lines = text.splitlines()
    y = height // 2 - (len(lines) * 20) // 2
    for line in lines:
        canvas.text_centered(0, width, y, line, 5, (190, 200, 207, 255))
        y += 48
    return canvas.rgba()


class Canvas:
    def __init__(self, width: int, height: int, fill: tuple[int, int, int, int] | None = None):
        self.width = width
        self.height = height
        self.data = bytearray(width * height * 4)
        if fill is not None:
            self.rect(0, 0, width, height, fill)

    def rect(self, x: int, y: int, width: int, height: int, color: tuple[int, int, int, int]) -> None:
        x0 = max(0, x)
        y0 = max(0, y)
        x1 = min(self.width, x + width)
        y1 = min(self.height, y + height)
        if x0 >= x1 or y0 >= y1:
            return
        pixel = bytes(color)
        row = bytearray(pixel * (x1 - x0))
        for yy in range(y0, y1):
            start = (yy * self.width + x0) * 4
            self.data[start:start + len(row)] = row

    def pixel(self, x: int, y: int, color: tuple[int, int, int, int]) -> None:
        if 0 <= x < self.width and 0 <= y < self.height:
            index = (y * self.width + x) * 4
            self.data[index:index + 4] = bytes(color)

    def text_width(self, text: str, scale: int = 1) -> int:
        return len(text) * 6 * scale

    def text(self, x: int, y: int, text: str, scale: int, color: tuple[int, int, int, int]) -> None:
        cursor = x
        for char in text.upper():
            glyph = GLYPHS.get(char, GLYPHS["?"])
            for row, bits in enumerate(glyph):
                for col, bit in enumerate(bits):
                    if bit == "1":
                        self.rect(
                            cursor + col * scale,
                            y + row * scale,
                            scale,
                            scale,
                            color,
                        )
            cursor += 6 * scale

    def text_fit(
        self,
        x: int,
        y: int,
        text: str,
        scale: int,
        color: tuple[int, int, int, int],
        max_width: int,
    ) -> None:
        text = text.upper()
        max_chars = max(1, max_width // (6 * scale))
        if len(text) > max_chars:
            text = text[: max(1, max_chars - 3)] + "..."
        self.text(x, y, text, scale, color)

    def text_centered(self, x: int, width: int, y: int, text: str, scale: int, color: tuple[int, int, int, int]) -> None:
        self.text(x + max(0, (width - self.text_width(text, scale)) // 2), y, text, scale, color)

    def rgba(self) -> bytes:
        return bytes(self.data)


def png_chunk(tag: bytes, data: bytes) -> bytes:
    return (
        struct.pack(">I", len(data))
        + tag
        + data
        + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    )


def write_png(path: Path, width: int, height: int, rgba: bytes) -> None:
    if len(rgba) != width * height * 4:
        raise ValueError(f"RGBA byte count mismatch for {path}")
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)  # PNG filter type: none
        raw.extend(rgba[y * stride:(y + 1) * stride])
    png = bytearray(b"\x89PNG\r\n\x1a\n")
    png.extend(png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
    png.extend(png_chunk(b"IDAT", zlib.compress(bytes(raw), 6)))
    png.extend(png_chunk(b"IEND", b""))
    path.write_bytes(png)




def find_ffmpeg(explicit: str | None) -> str:
    candidates = [explicit] if explicit else []
    candidates.extend([shutil.which("ffmpeg"), "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg"])
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return candidate
    raise FileNotFoundError("ffmpeg not found; pass --ffmpeg /path/to/ffmpeg")


def ffmpeg_version(ffmpeg: str) -> str:
    try:
        result = subprocess.run(
            [ffmpeg, "-hide_banner", "-version"],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        return result.stdout.splitlines()[0] if result.stdout else "unknown"
    except (OSError, subprocess.SubprocessError):
        return "unknown"


def probe_video(ffprobe: str | None, video: Path) -> dict | None:
    if not ffprobe:
        return None
    try:
        result = subprocess.run(
            [
                ffprobe,
                "-v", "error",
                "-count_frames",
                "-select_streams", "v:0",
                "-show_entries", "stream=width,height,r_frame_rate,duration,nb_read_frames",
                "-of", "json",
                str(video),
            ],
            check=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        payload = json.loads(result.stdout)
        streams = payload.get("streams") or []
        return streams[0] if streams else None
    except (OSError, subprocess.SubprocessError, json.JSONDecodeError):
        return None


def write_timeline(path: Path, selected: list[SelectedItem]) -> None:
    fields = [
        "timeline_frame", "stage", "stage_index", "csv_frame", "time",
        "stage_meaning", "real_key",
        "before_status", "before_hold_count", "before_film_frame", "before_csv_frame",
        "before_image", "after_status", "after_hold_count", "after_film_frame",
        "after_csv_frame", "after_image",
        "before_cmd", "after_cmd", "before_path_speed_mps", "after_path_speed_mps",
        "before_forward_speed_mps", "after_forward_speed_mps",
        "before_right_speed_mps", "after_right_speed_mps",
        "before_actor_yaw_deg", "after_actor_yaw_deg",
        "before_mesh_world_yaw_deg", "after_mesh_world_yaw_deg",
        "before_mesh_axis_yaw_deg", "after_mesh_axis_yaw_deg",
        "before_mesh_axis_yaw_stage_delta_deg", "after_mesh_axis_yaw_stage_delta_deg",
        "before_control_yaw_deg", "after_control_yaw_deg",
        "before_mesh_axis_to_actor_deg", "after_mesh_axis_to_actor_deg",
        "before_left_planted", "after_left_planted", "before_right_planted", "after_right_planted",
        "before_left_plants", "after_left_plants", "before_right_plants", "after_right_plants",
    ]
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for timeline_index, selected_item in enumerate(selected):
            item = selected_item.item
            b = item.before_row
            a = item.after_row
            writer.writerow({
                "timeline_frame": timeline_index,
                "stage": item.stage,
                "stage_index": item.stage_index,
                "csv_frame": item.frame,
                "time": f"{item.time:.5f}",
                "stage_meaning": STAGE_MEANING.get(item.stage, ""),
                "real_key": STAGE_KEY.get(item.stage, ""),
                "before_status": selected_item.before.status_short,
                "before_hold_count": selected_item.before.hold_count,
                "before_film_frame": selected_item.before.film_frame or "",
                "before_csv_frame": selected_item.before.csv_frame or "",
                "before_image": str(selected_item.before.image or ""),
                "after_status": selected_item.after.status_short,
                "after_hold_count": selected_item.after.hold_count,
                "after_film_frame": selected_item.after.film_frame or "",
                "after_csv_frame": selected_item.after.csv_frame or "",
                "after_image": str(selected_item.after.image or ""),
                "before_cmd": command_text(b),
                "after_cmd": command_text(a),
                "before_path_speed_mps": f"{number(b, 'path_speed_mps'):.4f}",
                "after_path_speed_mps": f"{number(a, 'path_speed_mps'):.4f}",
                "before_forward_speed_mps": f"{number(b, 'forward_speed_mps'):+.4f}",
                "after_forward_speed_mps": f"{number(a, 'forward_speed_mps'):+.4f}",
                "before_right_speed_mps": f"{number(b, 'right_speed_mps'):+.4f}",
                "after_right_speed_mps": f"{number(a, 'right_speed_mps'):+.4f}",
                "before_actor_yaw_deg": f"{number(b, 'actor_yaw_deg'):.3f}",
                "after_actor_yaw_deg": f"{number(a, 'actor_yaw_deg'):.3f}",
                "before_mesh_world_yaw_deg": f"{number(b, 'mesh_world_yaw_deg'):.3f}",
                "after_mesh_world_yaw_deg": f"{number(a, 'mesh_world_yaw_deg'):.3f}",
                "before_mesh_axis_yaw_deg": f"{number(b, 'mesh_axis_yaw_deg'):.3f}",
                "after_mesh_axis_yaw_deg": f"{number(a, 'mesh_axis_yaw_deg'):.3f}",
                "before_mesh_axis_yaw_stage_delta_deg": f"{number(b, 'mesh_axis_yaw_stage_delta_deg'):+.3f}",
                "after_mesh_axis_yaw_stage_delta_deg": f"{number(a, 'mesh_axis_yaw_stage_delta_deg'):+.3f}",
                "before_control_yaw_deg": f"{number(b, 'control_yaw_deg'):.3f}",
                "after_control_yaw_deg": f"{number(a, 'control_yaw_deg'):.3f}",
                "before_mesh_axis_to_actor_deg": f"{number(b, 'mesh_axis_to_actor_deg'):+.3f}",
                "after_mesh_axis_to_actor_deg": f"{number(a, 'mesh_axis_to_actor_deg'):+.3f}",
                "before_left_planted": integer(b, "left_planted"),
                "after_left_planted": integer(a, "left_planted"),
                "before_right_planted": integer(b, "right_planted"),
                "after_right_planted": integer(a, "right_planted"),
                "before_left_plants": integer(b, "left_plants"),
                "after_left_plants": integer(a, "left_plants"),
                "before_right_plants": integer(b, "right_plants"),
                "after_right_plants": integer(a, "right_plants"),
            })


def side_summary(side: SideData, timeline: list[TimelineItem]) -> dict:
    selected = select_side(side, timeline)
    exact = sum(1 for item in selected if item.exact)
    holds = sum(1 for item in selected if item.status_short in {"HOLD", "MISSING_PNG"})
    pre_roll = sum(1 for item in selected if item.status_short == "PRE_ROLL")
    no_row = sum(1 for item in selected if item.status_short == "NO_CSV_ROW")
    return {
        "root": str(side.root),
        "motion_csv": str(side.motion_path),
        "film_index": str(side.film_path),
        "csv_rows": len(side.rows),
        "film_index_rows": len(side.entries),
        "frame_pngs": len(side.frame_pngs),
        "stage_pngs": len(side.stage_pngs),
        "first_index_csv_frame": side.first_csv_frame,
        "first_existing_png_csv_frame": side.first_image_csv_frame,
        "selected_exact_frames": exact,
        "selected_hold_frames": holds,
        "selected_pre_roll_frames": pre_roll,
        "selected_no_csv_row_frames": no_row,
        "missing_png_index_rows": sum(1 for entry in side.entries if not entry.image_exists),
        "duplicate_film_keys": [f"{stage}:{frame}" for stage, frame in side.duplicate_film_keys],
        "stages_in_csv": sorted({row.get("stage", "") for row in side.rows}),
        "stages_in_film_index": sorted({entry.stage for entry in side.entries}),
    }


def virtual_frame_name(directory: Path, index: int) -> Path:
    return directory / f"{index:06d}.png"


def link_or_copy(source: Path, target: Path) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    try:
        os.symlink(source.resolve(), target)
    except OSError:
        shutil.copy2(source, target)


def build_hud_files(
    temp: Path,
    selected: list[SelectedItem],
    before: SideData,
    after: SideData,
    width: int,
    height: int,
    hud_mode: str,
    warmup_frames: int,
    fps: int,
    windowed: bool,
    label_before: str,
    label_after: str,
) -> tuple[Path, Path, Path]:
    hud_dir = temp / "hud"
    before_dir = temp / "before_frames"
    after_dir = temp / "after_frames"
    hud_dir.mkdir(parents=True, exist_ok=True)
    before_dir.mkdir(parents=True, exist_ok=True)
    after_dir.mkdir(parents=True, exist_ok=True)
    placeholder = temp / "no_image.png"
    write_png(placeholder, width // 2, height, draw_placeholder(width // 2, height))
    for index, selected_item in enumerate(selected):
        before_source = selected_item.before.image or placeholder
        after_source = selected_item.after.image or placeholder
        # Unique virtual filenames make held frames ordinary image2 inputs;
        # no duplicate timestamps or concat-demuxer shortcuts enter the edit.
        link_or_copy(before_source, virtual_frame_name(before_dir, index))
        link_or_copy(after_source, virtual_frame_name(after_dir, index))
        hud_path = hud_dir / f"{index:06d}.png"
        write_png(
            hud_path,
            width,
            height,
            draw_hud(
                width,
                height,
                selected_item.item,
                selected_item.before,
                selected_item.after,
                before,
                after,
                hud_mode,
                warmup_frames,
                fps,
                windowed,
                label_before,
                label_after,
            ),
        )
    return before_dir, after_dir, hud_dir


def render(
    ffmpeg: str,
    before_dir: Path,
    after_dir: Path,
    hud_dir: Path,
    video: Path,
    frames: int,
    fps: int,
    panel_width: int,
    panel_height: int,
    crf: int,
) -> list[str]:
    filter_complex = (
        f"[0:v]fps={fps},scale={panel_width}:{panel_height}:force_original_aspect_ratio=decrease,"
        f"pad={panel_width}:{panel_height}:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1[left];"
        f"[1:v]fps={fps},scale={panel_width}:{panel_height}:force_original_aspect_ratio=decrease,"
        f"pad={panel_width}:{panel_height}:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1[right];"
        f"[left][right]hstack=inputs=2[base];"
        f"[2:v]format=rgba[hud];[base][hud]overlay=0:0:format=auto:shortest=1,format=yuv420p[v]"
    )
    command = [
        ffmpeg,
        "-hide_banner",
        "-loglevel", "warning",
        "-y",
        "-framerate", str(fps), "-start_number", "0", "-i", str(before_dir / "%06d.png"),
        "-framerate", str(fps), "-start_number", "0", "-i", str(after_dir / "%06d.png"),
        "-framerate", str(fps), "-start_number", "0", "-i", str(hud_dir / "%06d.png"),
        "-filter_complex", filter_complex,
        "-map", "[v]",
        "-frames:v", str(frames),
        "-r", str(fps),
        "-an",
        "-c:v", "libx264",
        "-preset", "medium",
        "-crf", str(crf),
        "-pix_fmt", "yuv420p",
        "-movflags", "+faststart",
        str(video),
    ]
    print("Rendering:", " ".join(command))
    subprocess.run(command, check=True)
    return command


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", "--before-replay", dest="before", required=True, type=Path, help="old replay root")
    parser.add_argument("--after", required=True, type=Path, help="new replay root")
    parser.add_argument("--out", required=True, type=Path, help="output directory for ab_motion.mp4 and reports")
    parser.add_argument("--hud", choices=("none", "input", "speed", "yaw", "feet", "all"), default="all", help="instrumentation family; all stacks the four families")
    parser.add_argument("--warmup-frames", type=int, default=3, help="declared global film warmup; shown in HUD and manifest")
    parser.add_argument("--fps", type=int, default=30, help="output timeline rate; use the replay's fixed-step rate (default 30)")
    parser.add_argument("--panel-width", type=int, default=1280, help="per-side output width")
    parser.add_argument("--panel-height", type=int, default=720, help="per-side output height")
    parser.add_argument("--crf", type=int, default=16, help="libx264 quality; lower is higher quality")
    parser.add_argument("--start-master-frame", type=int, default=0, help="diagnostic window start after full-timeline alignment")
    parser.add_argument("--max-master-frames", type=int, default=None, help="diagnostic window length; default is the full timeline")
    parser.add_argument("--plan-only", action="store_true", help="write timeline/manifest but do not launch ffmpeg")
    parser.add_argument("--keep-temp", action="store_true", help="keep HUD and virtual-frame intermediates; print their temp path")
    parser.add_argument("--ffmpeg", default=None, help="ffmpeg executable")
    parser.add_argument("--ffprobe", default=None, help="ffprobe executable; inferred when possible")
    parser.add_argument("--label-before", default="BEFORE (OLD)", help="manifest label for the before side")
    parser.add_argument("--label-after", default="AFTER (NEW)", help="manifest label for the after side")
    args = parser.parse_args(argv)

    if args.warmup_frames < 0:
        parser.error("--warmup-frames must be nonnegative")
    if args.fps <= 0 or args.panel_width <= 0 or args.panel_height <= 0:
        parser.error("fps and panel dimensions must be positive")
    if args.crf < 0 or args.crf > 51:
        parser.error("--crf must be between 0 and 51")
    if args.max_master_frames is not None and args.max_master_frames <= 0:
        parser.error("--max-master-frames must be positive when supplied")

    before = load_side(args.before)
    after = load_side(args.after)
    full_timeline, _ = make_master(before, after, 0, None)
    chosen, alignment = make_master(before, after, args.start_master_frame, args.max_master_frames)
    windowed = args.start_master_frame != 0 or args.max_master_frames is not None

    # Align full timeline first, then slice selections. This ensures a later
    # diagnostic window can still hold the last actual image from before it.
    before_full = select_side(before, full_timeline)
    after_full = select_side(after, full_timeline)
    by_key_before = {item.key: selection for item, selection in zip(full_timeline, before_full)}
    by_key_after = {item.key: selection for item, selection in zip(full_timeline, after_full)}
    selected = [
        SelectedItem(
            item=item,
            before=by_key_before[item.key],
            after=by_key_after[item.key],
        )
        for item in chosen
    ]

    args.out.mkdir(parents=True, exist_ok=True)
    output_video = args.out / "ab_motion.mp4"
    manifest_path = args.out / "ab_motion_manifest.json"
    timeline_path = args.out / "ab_timeline.csv"
    write_timeline(timeline_path, selected)

    manifest = {
        "schema": 1,
        "tool": "Tools/motion_review/make_ab_film.py",
        "created_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "labels": {"before": args.label_before, "after": args.label_after},
        "contract": {
            "alignment_key": "(stage, csv_frame)",
            "one_output_frame_per_master_csv_sample": True,
            "rendered_scope": "diagnostic_window" if windowed else "full_timeline",
            "missing_or_gapped_png": "hold last actual continuous frame and label it; never use film/stages as a substitute",
            "global_warmup_frames": args.warmup_frames,
            "pre_roll": "CSV frames before the first film/index.csv entry are labeled PRE_ROLL, not cropped",
            "action_filtering": "none; turn180, reversals and stop/settle frames remain on the timeline",
            "fps": args.fps,
            "hud": args.hud,
            "panel_size": [args.panel_width, args.panel_height],
            "output_size": [args.panel_width * 2, args.panel_height],
        },
        "before": side_summary(before, full_timeline),
        "after": side_summary(after, full_timeline),
        "alignment": alignment,
        "outputs": {
            "video": str(output_video),
            "timeline_csv": str(timeline_path),
            "manifest": str(manifest_path),
        },
        "input_command": " ".join([sys.executable, *sys.argv]),
    }

    if args.plan_only:
        manifest["render"] = {"status": "plan-only"}
        manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(json.dumps({"status": "plan-only", "manifest": str(manifest_path), "timeline": str(timeline_path)}, indent=2))
        return 0

    ffmpeg = find_ffmpeg(args.ffmpeg)
    ffprobe = args.ffprobe or shutil.which("ffprobe") or "/opt/homebrew/bin/ffprobe"
    ffprobe = ffprobe if Path(ffprobe).is_file() else None
    manifest["ffmpeg"] = {"path": ffmpeg, "version": ffmpeg_version(ffmpeg)}

    temp_path = Path(tempfile.mkdtemp(prefix="aw-ab-film-"))
    try:
        before_frames_dir, after_frames_dir, hud_dir = build_hud_files(
            temp_path,
            selected,
            before,
            after,
            args.panel_width * 2,
            args.panel_height,
            args.hud,
            args.warmup_frames,
            args.fps,
            windowed,
            args.label_before,
            args.label_after,
        )
        command = render(
            ffmpeg,
            before_frames_dir,
            after_frames_dir,
            hud_dir,
            output_video,
            len(selected),
            args.fps,
            args.panel_width,
            args.panel_height,
            args.crf,
        )
        manifest["render"] = {
            "status": "ok" if output_video.is_file() else "missing-output",
            "command": command,
            "temp_dir": str(temp_path) if args.keep_temp else None,
            "probe": probe_video(ffprobe, output_video),
        }
        if not output_video.is_file():
            raise RuntimeError(f"ffmpeg completed without creating {output_video}")
    finally:
        if args.keep_temp:
            print("Kept intermediates:", temp_path)
        else:
            shutil.rmtree(temp_path, ignore_errors=True)

    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({
        "status": "ok",
        "video": str(output_video),
        "frames": len(selected),
        "timeline": str(timeline_path),
        "manifest": str(manifest_path),
        "hud": args.hud,
        "before_holds": manifest["before"]["selected_hold_frames"],
        "after_holds": manifest["after"]["selected_hold_frames"],
    }, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
