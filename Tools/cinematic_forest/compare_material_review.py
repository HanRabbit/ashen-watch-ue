#!/usr/bin/env python3
"""Compare same-camera before/after StormFir forest captures without grading.

Usage:
  python3 Tools/cinematic_forest/compare_material_review.py \
    Saved/CinematicReview/repair-113559/forest \
    /tmp/aw-storm-fir-review-115229 \
    Saved/CinematicReview/stormfir-material-fix
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
from pathlib import Path

from PIL import Image, ImageDraw, ImageStat
import numpy as np

VIEWS = ("fir-rampart", "fir-northwalk", "fir-stand-detail")


def sha(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def main() -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("before", type=Path)
    p.add_argument("after", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()

    a.out.mkdir(parents=True, exist_ok=True)
    rows = {}
    montage = Image.new("RGB", (1280, 3 * (360 + 24) + 30), "#171b1e")
    draw = ImageDraw.Draw(montage)
    draw.text((10, 8), "BEFORE | generic Interchange: cyan albedo + ORM.R metallic", fill="white")
    draw.text((650, 8), "AFTER | project-local wet conifer graph", fill="white")
    for index, name in enumerate(VIEWS):
        before_path = a.before / f"{name}.png"
        after_path = a.after / f"{name}.png"
        before = Image.open(before_path).convert("RGB")
        after = Image.open(after_path).convert("RGB")
        if before.size != after.size:
            raise ValueError(f"{name}: size changed {before.size} -> {after.size}")
        b = np.asarray(before, dtype=np.float32) / 255.0
        c = np.asarray(after, dtype=np.float32) / 255.0
        cyan = (b[..., 2] - b[..., 0]) > 0.08
        changed = np.max(np.abs(c - b), axis=2) > 0.03
        sample = c[cyan] if cyan.any() else c.reshape(-1, 3)
        rows[name] = {
            "size": list(before.size),
            "before_sha256": sha(before_path),
            "after_sha256": sha(after_path),
            "before_mean_rgb_0_255": [round(v, 3) for v in ImageStat.Stat(before).mean],
            "after_mean_rgb_0_255": [round(v, 3) for v in ImageStat.Stat(after).mean],
            "before_blue_minus_red": round(float(np.mean(b[..., 2] - b[..., 0])), 5),
            "after_blue_minus_red": round(float(np.mean(c[..., 2] - c[..., 0])), 5),
            "cyan_pixel_fraction_before": round(float(cyan.mean()), 5),
            "after_mean_rgb_on_before_cyan_pixels_0_255": [round(float(v * 255), 3) for v in sample.mean(axis=0)],
            "changed_pixel_fraction": round(float(changed.mean()), 5),
        }
        y = 30 + index * (360 + 24)
        montage.paste(before.resize((640, 360), Image.Resampling.LANCZOS), (0, y))
        montage.paste(after.resize((640, 360), Image.Resampling.LANCZOS), (640, y))
        draw.text((8, y + 363), name + " | before", fill="#ddd")
        draw.text((648, y + 363), name + " | after", fill="#ddd")
        shutil.copy2(before_path, a.out / f"{name}-before.png")
        shutil.copy2(after_path, a.out / f"{name}-after.png")

    montage.save(a.out / "same-camera-before-after.jpg", quality=94, subsampling=0)
    report = {
        "schema": 1,
        "camera_views": list(VIEWS),
        "comparison_image": str((a.out / "same-camera-before-after.jpg").resolve()),
        "images": rows,
        "note": "Same CSV cameras and renderer tier; the material is the intended visual variable.",
    }
    (a.out / "review.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
