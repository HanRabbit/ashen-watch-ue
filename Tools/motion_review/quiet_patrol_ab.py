"""A matched-input Warden comparison: crops the two actual witness views, no retiming or grade."""

import argparse
import csv
import json
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def rows(path):
    with path.open() as f:
        return list(csv.DictReader(f))


def delta(x, y):
    return (float(x) - float(y) + 180.0) % 360.0 - 180.0


def inspect(folder):
    telemetry = rows(folder / "motion_review.csv")
    index = rows(folder / "film/index.csv")
    report = json.loads((folder / "motion_analysis.json").read_text())
    assert all(c["ok"] for c in report["checks"]), [
        c for c in report["checks"] if not c["ok"]
    ]
    assert len(list((folder / "film/frames").glob("*.png"))) == len(index)
    checks = {}
    for key in ("diag_forward_right", "strafe", "back", "reverse_on_move"):
        group = [r for r in telemetry if r["stage"] == key]
        prev = telemetry[int(group[0]["frame"]) - 1]

        def ms(r, start=float(prev["time"])):
            return round((float(r["time"]) - start) * 1000)

        def yaw(r):
            return float(r["mesh_axis_yaw_deg"])

        # Measure against actual input, never the final mesh yaw (which could itself be wrong).
        target = (
            float(group[0]["control_yaw_deg"])
            + {
                "diag_forward_right": 45,
                "strafe": 90,
                "back": 180,
                "reverse_on_move": 180,
            }[key]
        )
        out_of_band = [
            i for i, r in enumerate(group) if abs(delta(yaw(r), target)) > 10.0
        ]
        steps = [abs(delta(yaw(b), yaw(a))) for a, b in zip([prev] + group, group)]
        checks[key] = {
            "first_visible_3deg_ms": ms(
                next(r for r in group if abs(delta(yaw(r), yaw(prev))) >= 3.0)
            ),
            "within_10deg_and_stays_ms": ms(group[max(out_of_band, default=-1) + 1]),
            "max_display_step_deg": round(max(steps), 2),
        }
        if key == "reverse_on_move":
            forward = [float(r["forward_speed_mps"]) for r in group]
            checks[key].update(
                old_axis_positive_drift_cm=round(
                    sum(max(v, 0.0) for v in forward) * 100.0 / 30.0, 1
                ),
                new_direction_travel_ms=ms(
                    next(r for r in group if float(r["forward_speed_mps"]) < -0.05)
                ),
            )
    return telemetry, index, checks


def make_film(before, after, out, label="QUIET PATROL"):
    a, ai, ma = inspect(before)
    b, bi, mb = inspect(after)
    assert len(ai) == len(bi) and all(
        x["film_frame"] == y["film_frame"]
        and x["csv_frame"] == y["csv_frame"]
        and x["stage"] == y["stage"]
        for x, y in zip(ai, bi)
    )
    assert len(a) == len(b) and all(
        x[k] == y[k]
        for x, y in zip(a, b)
        for k in ("cmd_forward", "cmd_strafe", "cmd_sprint", "stage", "frame")
    ), "keyboard stage mismatch"
    assert all(
        abs(delta(x["control_yaw_deg"], y["control_yaw_deg"])) < 1 for x, y in zip(a, b)
    ), "desktop input contaminated one view"
    out.mkdir(parents=True, exist_ok=True)
    (out / "turns.json").write_text(
        json.dumps(
            {
                "fps": 30,
                "time_origin": "last sample immediately before the input stage",
                "before": ma,
                "after": mb,
            },
            indent=2,
        )
        + "\n"
    )
    width, half, view_h, band = 1280, 640, 490, 52
    header = Image.new("RGB", (width, band), "#181817")
    draw = ImageDraw.Draw(header)
    font = ImageFont.truetype("Arial.ttf", 21)
    small = ImageFont.truetype("Arial.ttf", 17)
    for x, title in [(22, "01  /  PREVIOUS"), (half + 22, f"02  /  {label}")]:
        draw.text((x, 14), title, font=font, fill="#e4dcc9")
    labels = {
        "idle": "Stand",
        "walk": "Walk forward",
        "sprint": "Run",
        "stop": "Release",
        "strafe": "Turn right",
        "back": "Turn back",
        "settle": "Stop",
        "turn180": "Look behind / no movement",
        "walk_after_turn": "Walk after free look",
        "diag_forward_right": "45-degree redirect",
        "diag_stop": "Release",
        "advance": "Advance",
        "reverse_on_move": "Forward to reverse",
        "reverse_stop": "Release",
    }
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        header.save(tmp / "header.png")
        with (tmp / "footer.raw").open("wb") as raw:
            for i, x in enumerate(ai):
                im = Image.new("RGB", (width, 40), "#181817")
                d = ImageDraw.Draw(im)
                d.text((22, 9), labels[x["stage"]], font=small, fill="#e4dcc9")
                d.text(
                    (width - 250, 9),
                    "Same input   /   30 Hz PIE",
                    font=small,
                    fill="#c7c0af",
                )
                raw.write(im.tobytes())
        cmd = ["ffmpeg", "-loglevel", "error", "-y"]
        for folder in [before, after]:
            cmd += ["-framerate", "30", "-i", str(folder / "film/frames/%04d.png")]
        cmd += [
            "-loop",
            "1",
            "-framerate",
            "30",
            "-i",
            str(tmp / "header.png"),
            "-f",
            "rawvideo",
            "-pixel_format",
            "rgb24",
            "-video_size",
            f"{width}x40",
            "-framerate",
            "30",
            "-i",
            str(tmp / "footer.raw"),
        ]
        crop = f"crop=trunc(ih*.9*{half}/{view_h}/2)*2:trunc(ih*.9/2)*2,scale={half}:{view_h},setsar=1"
        cmd += [
            "-filter_complex",
            f"[0:v]{crop}[a];[1:v]{crop}[b];[a][b]hstack[m];[2:v][m][3:v]vstack=inputs=3:shortest=1,format=yuv420p[v]",
            "-map",
            "[v]",
            "-frames:v",
            str(len(ai)),
            "-an",
            "-c:v",
            "libx264",
            "-preset",
            "fast",
            "-crf",
            "17",
            "-movflags",
            "+faststart",
            str(out / "warden-ab.mp4"),
        ]
        subprocess.run(cmd, check=True)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "after", "out"):
        cli.add_argument(arg, type=Path)
    cli.add_argument("--label", default="QUIET PATROL")
    args = cli.parse_args()
    make_film(args.before, args.after, args.out, args.label)
