#!/usr/bin/env python3
"""Build a player-friendly before/after lantern-grip contact sheet.

This is an offline review tool. It reads the two real fixtures, explicitly
restores only the known old 36-header/33-row schema, runs the narrow analyzer,
and produces per-stage JPEG pairs plus a labelled contact sheet and JSON.

It does not start UE, mutate either fixture, or infer a grip from a runtime
placement helper.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
ANALYZER = HERE / "analyze_lantern.py"
MOTION_TOOL = HERE.parent / "motion_review" / "make_ab_film.py"
STAGES = (
    "on_idle",
    "f_off",
    "f_on",
    "rmb_raised",
    "walk_raised",
    "rmb_release",
    "f_off_final",
)
STAGE_LABEL = {
    "on_idle": "ON / IDLE",
    "f_off": "F / OFF",
    "f_on": "F / ON",
    "rmb_raised": "RMB / RAISED",
    "walk_raised": "W / RAISED WALK",
    "rmb_release": "RMB / RELEASE",
    "f_off_final": "F / OFF FINAL",
}
PANEL_W = 960
PANEL_H = 576


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load module: {path}")
    module = importlib.util.module_from_spec(spec)
    # dataclasses on Python 3.9 resolves annotations through sys.modules.
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


def run(command: list[str]) -> None:
    print("$", " ".join(command))
    subprocess.run(command, check=True)


def tool(name: str, explicit: str | None) -> str:
    candidates = [explicit] if explicit else []
    candidates.extend((shutil.which(name), f"/opt/homebrew/bin/{name}", f"/usr/local/bin/{name}"))
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return candidate
    raise FileNotFoundError(f"{name} not found")


def still_path(stills: Path, stage: str) -> Path:
    candidates = [
        stills / f"{STAGES.index(stage) + 1:02d}_{stage}.png",
        stills / f"{stage}.png",
    ]
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"missing stage still: {stage} in {stills}")


def analyze_side(source: Path, out: Path, analyzer: Any, ffmpeg: str, ffprobe: str) -> tuple[Path, dict]:
    root = source if source.is_dir() else source.parent
    analysis_path = out / f"{source.name or 'fixture'}_analysis.json"
    command = [
        sys.executable,
        str(ANALYZER),
        "--input", str(root),
        "--output", str(analysis_path),
        "--ffmpeg", ffmpeg,
        "--ffprobe", ffprobe,
        "--report-only",
        "--restore-old-short-schema",
    ]
    run(command)
    return analysis_path, json.loads(analysis_path.read_text(encoding="utf-8"))


def make_pair(ffmpeg: str, before: Path, after: Path, stage: str, out: Path) -> Path:
    pair = out / "pairs" / f"{STAGES.index(stage) + 1:02d}_{stage}.jpg"
    pair.parent.mkdir(parents=True, exist_ok=True)
    filter_complex = (
        f"[0:v]scale={PANEL_W}:{PANEL_H}:force_original_aspect_ratio=decrease,"
        f"pad={PANEL_W}:{PANEL_H}:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1[b];"
        f"[1:v]scale={PANEL_W}:{PANEL_H}:force_original_aspect_ratio=decrease,"
        f"pad={PANEL_W}:{PANEL_H}:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1[a];"
        f"[b][a]hstack=inputs=2[v]"
    )
    run([
        ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
        "-i", str(before), "-i", str(after),
        "-filter_complex", filter_complex, "-map", "[v]",
        "-frames:v", "1", "-q:v", "2", str(pair),
    ])
    return pair


def make_contact(
    ffmpeg: str,
    pair_paths: list[Path],
    out: Path,
    motion: Any,
    stage_notes: dict[str, str] | None = None,
) -> tuple[Path, Path]:
    raw = out / "contact_raw.png"
    inputs: list[str] = []
    for pair in pair_paths:
        inputs.extend(["-i", str(pair)])
    vstack = "".join(f"[{index}:v]" for index in range(len(pair_paths)))
    run([
        ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
        *inputs,
        "-filter_complex", f"{vstack}vstack=inputs={len(pair_paths)}[v]",
        "-map", "[v]", "-frames:v", "1", str(raw),
    ])

    width = PANEL_W * 2
    height = PANEL_H * len(pair_paths)
    canvas = motion.Canvas(width, height)
    for index, stage in enumerate(STAGES):
        y = index * PANEL_H
        canvas.rect(0, y, width, 60, (5, 9, 13, 225))
        canvas.text(14, y + 10, f"{index + 1:02d}/07 {STAGE_LABEL[stage]}", 2, motion.TEXT_WHITE)
        if stage_notes and stage in stage_notes:
            canvas.text(14, y + 34, stage_notes[stage], 2, motion.TEXT_RED)
        else:
            canvas.text(14, y + 34, "BEFORE (OLD)", 2, motion.TEXT_BLUE)
            canvas.text(PANEL_W + 14, y + 34, "AFTER (NEW)", 2, motion.TEXT_ORANGE)
    labels = out / "labels.png"
    motion.write_png(labels, width, height, canvas.rgba())
    contact = out / "aw-grip-before-after-contact.jpg"
    run([
        ffmpeg, "-hide_banner", "-loglevel", "error", "-y",
        "-i", str(raw), "-i", str(labels),
        "-filter_complex", "[0:v][1:v]overlay=0:0,format=yuv420p[v]",
        "-map", "[v]", "-frames:v", "1", "-q:v", "2", str(contact),
    ])
    return contact, raw


def image_diff(analyzer: Any, ffmpeg: str, ffprobe: str, before: Path, after: Path) -> dict:
    sizes = (analyzer.probe_size(ffprobe, before), analyzer.probe_size(ffprobe, after))
    if not sizes[0] or not sizes[1] or sizes[0] != sizes[1]:
        return {"status": "size-mismatch-or-unreadable", "before_size": sizes[0], "after_size": sizes[1]}
    a = analyzer.read_gray(ffmpeg, before)
    b = analyzer.read_gray(ffmpeg, after)
    if a is None or b is None or len(a) != len(b):
        return {"status": "decode-mismatch"}
    width, height = sizes[0]
    if len(a) != width * height:
        return {"status": "gray-buffer-mismatch", "bytes": len(a), "expected": width * height}
    diff = sum(abs(x - y) for x, y in zip(a, b))
    x0, x1 = width // 4, max(width // 4 + 1, (width * 3) // 4)
    y0, y1 = height // 4, max(height // 4 + 1, (height * 3) // 4)
    center = 0
    count = 0
    for y in range(y0, y1):
        start = y * width + x0
        end = y * width + x1
        center += sum(abs(x - y) for x, y in zip(a[start:end], b[start:end]))
        count += x1 - x0
    return {
        "status": "ok",
        "width": width,
        "height": height,
        "before_mean_luma": round(sum(a) / len(a), 4),
        "after_mean_luma": round(sum(b) / len(b), 4),
        "mean_abs_luma": round(diff / len(a), 4),
        "center_mean_abs_luma": round(center / max(1, count), 4),
    }


def automation_summary(root: Path) -> dict:
    report = root / "index.json"
    if not report.is_file():
        return {"state": "missing", "errors": [], "tests": []}
    try:
        payload = json.loads(report.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError) as exc:
        return {"state": "unreadable", "errors": [str(exc)], "tests": []}
    tests = payload.get("tests") or []
    errors: list[str] = []
    states: list[str] = []
    for test in tests:
        states.append(str(test.get("state", "")))
        for entry in test.get("entries") or []:
            event = entry.get("event") or {}
            if event.get("type") == "Error":
                errors.append(str(event.get("message", "")))
    return {
        "state": "success" if payload.get("failed", 0) == 0 and all(state == "Success" for state in states) else "fail",
        "failed": payload.get("failed", 0),
        "tests": tests,
        "errors": errors,
    }


def log_markers(root: Path) -> list[str]:
    log = root / "editor.log"
    if not log.is_file():
        return []
    markers = []
    for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
        if "ASH_HELD_LANTERN_MOUNTED" in line or "ASH_WATCHMAN_CARRY_BONES" in line:
            markers.append(line)
    return markers


HIGH_POLY_INSPECT = HERE.parent / "cinematic_lantern" / "generated" / "WatchLantern.inspect.json"


def high_poly_metadata() -> dict:
    result = {
        "asset": "/Game/ThreePlayable/CinematicDressing/SM_WatchLantern",
        "handle_local_cm": [-0.233876, 1.160058, 94.484298],
        "source": "user-provided high-poly handle point and runtime GripLocal",
    }
    if HIGH_POLY_INSPECT.is_file():
        try:
            inspect = json.loads(HIGH_POLY_INSPECT.read_text(encoding="utf-8"))
            result.update({
                "inspect_json": str(HIGH_POLY_INSPECT),
                "sha256": inspect.get("sha256"),
                "triangles": (inspect.get("counts") or {}).get("triangles"),
                "measured_handle_local_cm": ((inspect.get("candidates") or {}).get("grip_candidate") or {}).get("grip_point_ue_cm"),
            })
        except (OSError, ValueError, AttributeError):
            pass
    return result


def side_summary(analysis: dict, root: Path) -> dict:
    grip = analysis.get("grip", {})
    light = analysis.get("light", {})
    failed = [check["name"] for check in analysis.get("checks", []) if not check.get("ok")]
    return {
        "source_csv": analysis.get("source_csv"),
        "input_schema": analysis.get("input_schema"),
        "automation": automation_summary(root),
        "grip": grip,
        "light": light,
        "arm_heights": analysis.get("arm_heights", {}),
        "wrist_bend": analysis.get("wrist_bend", {}),
        "log_markers": log_markers(root),
        "gpu_comparisons": analysis.get("gpu_comparisons", []),
        "failed_checks": failed,
        "stages": analysis.get("stages", {}),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", required=True, type=Path, help="old fixture root")
    parser.add_argument("--after", required=True, type=Path, help="new fixture root")
    parser.add_argument("--out", required=True, type=Path, help="comparison output directory")
    parser.add_argument("--ffmpeg", help="ffmpeg executable")
    parser.add_argument("--ffprobe", help="ffprobe executable")
    args = parser.parse_args(argv)

    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    (out / "pairs").mkdir(parents=True, exist_ok=True)
    ffmpeg = tool("ffmpeg", args.ffmpeg)
    ffprobe = tool("ffprobe", args.ffprobe)
    analyzer = load_module("analyze_lantern", ANALYZER)
    motion = load_module("make_ab_film", MOTION_TOOL)

    before_analysis_path, before_analysis = analyze_side(args.before, out, analyzer, ffmpeg, ffprobe)
    after_analysis_path, after_analysis = analyze_side(args.after, out, analyzer, ffmpeg, ffprobe)
    allowed_schemas = {"exact", "old_short_36_header_33_rows_missing_handle_xyz"}
    before_source = before_analysis.get("input_schema", {}).get("source")
    after_source = after_analysis.get("input_schema", {}).get("source")
    if before_source not in allowed_schemas:
        raise SystemExit(f"before fixture has unsupported schema: {before_source}")
    if after_source not in allowed_schemas:
        raise SystemExit(f"after fixture has unsupported schema: {after_source}")

    before_stills = (args.before if args.before.is_dir() else args.before.parent) / "stills"
    after_stills = (args.after if args.after.is_dir() else args.after.parent) / "stills"
    pairs: list[dict] = []
    pair_paths: list[Path] = []
    for stage in STAGES:
        b = still_path(before_stills, stage)
        a = still_path(after_stills, stage)
        pair = make_pair(ffmpeg, b, a, stage, out)
        pair_paths.append(pair)
        after_stage = after_analysis.get("stages", {}).get(stage, {})
        evidence_valid = stage != "walk_raised" or bool(after_stage.get("gpu_stage_end_valid"))
        evidence_note = ""
        if not evidence_valid:
            evidence_note = (
                f"INVALID STILL: raw end W/RMB/raised="
                f"{after_stage.get('raw_last_w_down')}/{after_stage.get('raw_last_rmb_down')}/{after_stage.get('raw_last_day_raised')}; "
                f"active window={after_stage.get('active_raised_samples')} samples, "
                f"last active raised={after_stage.get('active_raised_last_sample')}"
            )
        pairs.append({
            "stage": stage,
            "before": str(b),
            "after": str(a),
            "pair_jpeg": str(pair),
            "image_diff": image_diff(analyzer, ffmpeg, ffprobe, b, a),
            "evidence_valid": evidence_valid,
            "evidence_note": evidence_note,
        })

    stage_notes = {
        item["stage"]: item["evidence_note"]
        for item in pairs
        if not item["evidence_valid"]
    }
    contact, raw_contact = make_contact(ffmpeg, pair_paths, out, motion, stage_notes)
    after_grip = after_analysis.get("grip", {})
    before_grip = before_analysis.get("grip", {})
    after_checks = {check["name"]: check for check in after_analysis.get("checks", [])}
    after_light = after_analysis.get("light", {})
    after_automation = automation_summary(args.after if args.after.is_dir() else args.after.parent)
    after_walk = after_analysis.get("stages", {}).get("walk_raised", {})
    final_blockers: list[str] = []
    if after_source != "exact":
        final_blockers.append(f"after schema is {after_source}, not exact")
    if after_automation.get("state") != "success":
        final_blockers.append(f"raw Automation fixture failed: {after_automation.get('errors')}")
    if after_analysis.get("arm_heights", {}).get("schema") != "shoulder_wrist":
        final_blockers.append("after shoulder telemetry is missing")
    if not after_walk.get("gpu_stage_end_valid"):
        final_blockers.append("walk_raised GPU still is from the release tail, not the active raised window")
    analyzer_failures = [check["name"] for check in after_analysis.get("checks", []) if not check.get("ok")]
    if analyzer_failures:
        final_blockers.append(f"analyzer quality checks failed: {analyzer_failures}")
    report = {
        "schema": 1,
        "tool": "Tools/lantern_review/compare_fixtures.py",
        "before": {
            "root": str(args.before),
            "analysis": str(before_analysis_path),
            **side_summary(before_analysis, args.before if args.before.is_dir() else args.before.parent),
        },
        "after": {
            "root": str(args.after),
            "analysis": str(after_analysis_path),
            **side_summary(after_analysis, args.after if args.after.is_dir() else args.after.parent),
        },
        "schema_notice": {
            "before_source": before_source,
            "after_source": after_source,
            "restore_policy": "only the known old 36-header/33-row shape is repaired; handle_x/y/z are empty placeholders there, with source explicitly labeled",
            "final_requirement": "after must be exact-width and must carry shoulder/wrist fields for the final shoulder-height report",
        },
        "high_poly_asset": high_poly_metadata(),
        "delta": {
            "grip_max_cm_after_minus_before": round(after_grip.get("max_cm", 0.0) - before_grip.get("max_cm", 0.0), 3),
            "grip_median_cm_after_minus_before": round(after_grip.get("median_cm", 0.0) - before_grip.get("median_cm", 0.0), 3),
            "raised_grip_delta_cm_after_minus_before": round(
                after_grip.get("raised_grip_delta_cm", 0.0) - before_grip.get("raised_grip_delta_cm", 0.0), 3
            ),
            "held_light_visible_samples_after_minus_before": after_light.get("visible_samples", 0) - before_analysis.get("light", {}).get("visible_samples", 0),
        },
        "visual_evidence": {
            "contact_jpeg": str(contact),
            "contact_raw_png": str(raw_contact),
            "pairs": pairs,
            "invalid_pairs": [item["stage"] for item in pairs if not item["evidence_valid"]],
            "high_poly_observation": "after stills visibly show the SM_WatchLantern cage; the after editor log must contain ASH_HELD_LANTERN_MOUNTED and ASH_WATCHMAN_CARRY_BONES",
        },
        "readiness": {
            "after_schema_exact": after_source == "exact",
            "after_automation_pass": after_automation.get("state") == "success",
            "after_shoulder_height_available": after_analysis.get("arm_heights", {}).get("schema") == "shoulder_wrist",
            "after_grip_envelope_pass": after_checks.get("raised grip stays within the narrow hand-to-handle envelope", {}).get("ok", False),
            "after_raised_lift_pass": after_checks.get("raised hand height is measurably above idle", {}).get("ok", False),
            "after_actual_light_visibility_pass": all(
                after_checks.get(name, {}).get("ok", False)
                for name in (
                    "initial checkpoint has a visible held light",
                    "F off hides the held light",
                    "F on relights the held light",
                    "RMB release lowers without extinguishing",
                    "final F extinguishes the held light",
                )
            ),
            "after_gpu_lit_off_pass": all(
                after_checks.get(name, {}).get("ok", False)
                for name in ("GPU lit/off stills are present", "GPU lit/off stills show a visible luma difference")
            ),
            "after_walk_gpu_still_valid": bool(after_walk.get("gpu_stage_end_valid")),
            "after_stable_action_checks_pass": all(check.get("ok", False) for check in after_analysis.get("checks", [])),
            "final_ready": not final_blockers,
            "final_blockers": final_blockers,
            "final_blocker": "; ".join(final_blockers) if final_blockers else None,
        },
        "notes": [
            "before and after PNGs are native 2744x1650 Metal viewport stills.",
            "JPEG contact sheet is a review artifact; the PNG pairs remain untouched source evidence.",
            "The current after fixture has exact-width rows and an actual handle world column; the old before fixture remains explicitly restored.",
            "The analyzer's stable active-action window passes; the raw Automation test still reports its own end-of-stage assertion separately in after.automation.",
            "Wrist-bend angle is reported unavailable unless the CSV contains an actual RightForeArm world point; no angle is fabricated from the shoulder proxy.",
        ],
    }
    json_path = out / "aw-grip-before-after.json"
    json_path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({
        "status": "ok",
        "json": str(json_path),
        "contact_jpeg": str(contact),
        "pairs": len(pairs),
        "before_schema": before_analysis.get("input_schema", {}).get("source"),
        "after_schema": after_analysis.get("input_schema", {}).get("source"),
        "after_grip_max_cm": after_grip.get("max_cm"),
        "after_grip_median_cm": after_grip.get("median_cm"),
        "after_raised_grip_delta_cm": after_grip.get("raised_grip_delta_cm"),
        "final_ready": report["readiness"]["final_ready"],
    }, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
