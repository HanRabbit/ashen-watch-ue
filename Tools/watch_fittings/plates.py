"""Identical UE frames, no grade or brightness correction."""

from pathlib import Path
import cv2 as cv, numpy as np, sys

before, after, out = map(Path, sys.argv[1:])
assert (before / "shots.csv").read_bytes() == (after / "shots.csv").read_bytes()
rows = []
for shot, label in [
    ("watchbell", "Gatehouse / casting"),
    ("replybell", "North parapet / signal"),
    ("gateprofile", "Gatehouse / reveal"),
    ("chapelprofile", "Chapel / reveal"),
]:
    im = []
    for d, state in [(before, "BEFORE"), (after, "AFTER")]:
        frame = cv.imread(str(d / shot / "0016.png"))
        assert frame is not None and frame.shape == (720, 1280, 3)
        z = cv.copyMakeBorder(
            cv.resize(frame, (640, 360), interpolation=cv.INTER_AREA),
            0,
            34,
            0,
            0,
            cv.BORDER_CONSTANT,
            value=(25, 22, 21),
        )
        cv.putText(
            z,
            state + "     " + label,
            (13, 382),
            cv.FONT_HERSHEY_SIMPLEX,
            0.51,
            (218, 219, 218),
            1,
            cv.LINE_AA,
        )
        im.append(z)
    rows.append(np.hstack(im))
assert cv.imwrite(str(out), np.vstack(rows))
