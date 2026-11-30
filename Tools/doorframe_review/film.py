"""Make an ungraded 1:1 crop comparison from identical UE camera takes (OpenCV + ffmpeg)."""

import argparse
import subprocess
from pathlib import Path

import cv2 as cv
import numpy as np

# 768 x 504 native pixel windows covering the arch or the stepped column base.
TAKES = [
    ("gatecrown", "GATEHOUSE / OUTSIDE", 256, 60),
    ("gatecrownin", "GATEHOUSE / INSIDE", 256, 66),
    ("chapelsill", "CHAPEL / SILL", 84, 160),
]


def write_clip(before, after, output):
    for filename in ("renderer.txt", "shots.csv"):
        assert (before / filename).read_bytes() == (after / filename).read_bytes()
    frames = [sorted((before / name).glob("[0-9]*.png")) for name, *_ in TAKES]
    args = [
        "ffmpeg",
        "-nostdin",
        "-v",
        "error",
        "-y",
        "-f",
        "rawvideo",
        "-pixel_format",
        "bgr24",
        "-video_size",
        "1540x562",
        "-framerate",
        "30",
        "-i",
        "pipe:0",
        "-an",
        "-c:v",
        "libx264",
        "-crf",
        "15",
        "-pix_fmt",
        "yuv420p",
        "-movflags",
        "+faststart",
        str(output),
    ]
    sheet = []
    with subprocess.Popen(args, stdin=subprocess.PIPE) as ff:
        try:
            for (name, label, x, y), seq in zip(TAKES, frames):
                assert len(seq) == 64 and [p.name for p in seq] == [
                    p.name for p in sorted((after / name).glob("[0-9]*.png"))
                ]
                for i, path in enumerate(seq):
                    frame = np.full((562, 1540, 3), 22, np.uint8)
                    for dx, side, caption in (
                        (0, path, "BEFORE"),
                        (772, after / name / path.name, "AFTER"),
                    ):
                        im = cv.imread(str(side))
                        assert im.shape == (720, 1280, 3)
                        frame[0:504, dx : dx + 768] = im[y : y + 504, x : x + 768]
                        cv.putText(
                            frame,
                            caption,
                            (dx + 15, 541),
                            cv.FONT_HERSHEY_SIMPLEX,
                            0.65,
                            (225, 225, 225),
                            1,
                            cv.LINE_AA,
                        )
                        cv.putText(
                            frame,
                            label,
                            (dx + 150, 541),
                            cv.FONT_HERSHEY_SIMPLEX,
                            0.48,
                            (165, 165, 165),
                            1,
                            cv.LINE_AA,
                        )
                    ff.stdin.write(frame.tobytes())
                    if i == 30:
                        sheet.append(
                            cv.resize(frame, (770, 281), interpolation=cv.INTER_AREA)
                        )
        finally:
            ff.stdin.close()
        if ff.wait() != 0:
            raise RuntimeError("ffmpeg failed")
    if not cv.imwrite(str(output.with_suffix(".jpg")), np.vstack(sheet)):
        raise OSError("could not write contact sheet")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for arg in ("before", "after", "output"):
        ap.add_argument(arg, type=Path)
    a = ap.parse_args()
    write_clip(a.before, a.after, a.output)
