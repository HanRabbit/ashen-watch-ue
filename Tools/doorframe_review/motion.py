"""Flow-compensated luminance change on three fixed crops; lighting and TSR also contribute."""

import argparse
import json
from pathlib import Path

import cv2 as cv
import numpy as np

# Source is 1280x720, coordinates are left, top, right, bottom (exclusive).
ROIS = {
    "gatecrown": (280, 125, 945, 365),
    "gatecrownin": (280, 225, 945, 465),
    "chapelsill": (140, 326, 684, 550),
}


def measure(directory, shot, box):
    x0, y0, x1, y1 = box
    gy, gx = np.mgrid[: y1 - y0, : x1 - x0].astype("float32")
    hist = np.zeros(256, dtype=np.int64)

    def frame(index):
        img = cv.imread(str(directory / shot / f"{index:04}.png"), cv.IMREAD_GRAYSCALE)
        assert img is not None and img.shape == (720, 1280)
        return img[y0:y1, x0:x1].copy()

    lut = np.rint(255 * np.sqrt(np.arange(256) / 255)).astype("uint8")
    for i in range(0, 63, 2):
        a, b = frame(i), frame(i + 1)
        flow = cv.calcOpticalFlowFarneback(
            lut[a], lut[b], None, 0.5, 3, 19, 3, 5, 1.2, 0
        )
        xx, yy = gx + flow[:, :, 0], gy + flow[:, :, 1]
        valid = (xx >= 2) & (xx < x1 - x0 - 2) & (yy >= 2) & (yy < y1 - y0 - 2)
        aligned = cv.remap(b, xx, yy, cv.INTER_LINEAR)
        err = np.abs(aligned.astype(np.int16) - a)[valid]
        hist += np.bincount(err, minlength=256)
    return {
        "mean_abs_luma_8bit": round(float(hist @ np.arange(256) / hist.sum()), 3),
        "fraction_gt_8": round(float(hist[9:].sum() / hist.sum()), 6),
    }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "after", "out"):
        p.add_argument(arg, type=Path)
    args = p.parse_args()
    out = {
        "source": "1280x720, 32 moving-frame pairs per shot (0->1, 2->3, ..., 62->63)",
        "shots": {},
    }
    for shot, box in ROIS.items():
        out["shots"][shot] = {
            "roi_xyxy": box,
            "before": measure(args.before, shot, box),
            "after": measure(args.after, shot, box),
        }
    args.out.write_text(json.dumps(out, indent=2) + "\n")
    print(args.out.read_text())
