"""Fit the recorded Warden walk/run to a hooded patrol. All quantities are UE skeleton cm.
Keeps the authored contacts and phase; bakes edits to ordinary UE tracks (no additional runtime layer).
Run after the export mode of quiet_watch_assets.py, then run that script with AW_QUIET_BAKE=1.
"""

import json
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation as R

stage = Path(__file__).resolve().parents[2] / "Saved/QuietWatchBake"
# Only these chains are edited. Fingers/toes inherit their original local transforms.
parents = {
    "Hips": None,
    "Spine": "Hips",
    "Spine1": "Spine",
    "Spine2": "Spine1",
    "Neck": "Spine2",
    "Head": "Neck",
}
for side in ("Left", "Right"):
    for chain in (
        ("Spine2", "Shoulder", "Arm", "ForeArm", "Hand"),
        ("Hips", "UpLeg", "Leg", "Foot", "ToeBase"),
    ):
        parent = chain[0]
        for name in chain[1:]:
            parents[side + name] = parent
            parent = side + name


class Pose:
    def __init__(self, frame):
        self.t = {b: np.array(frame[b][0]) for b in parents}
        self.r = {b: R.from_quat(frame[b][1]) for b in parents}
        self.fk()

    def fk(self):
        self.pos, self.rot = {}, {}
        for b, p in parents.items():
            self.pos[b] = self.pos[p] + self.rot[p].apply(self.t[b]) if p else self.t[b]
            self.rot[b] = self.rot[p] * self.r[b] if p else self.r[b]

    def set_world_rotation(self, b, r):
        parent = parents[b]
        self.r[b] = self.rot[parent].inv() * r if parent else r
        self.fk()

    def aim(self, b, child, goal):
        a = unit(self.pos[child] - self.pos[b])
        d = unit(goal - self.pos[b])
        cross = np.cross(a, d)
        turn = R.from_quat(np.r_[cross, 1.0 + a @ d])
        self.set_world_rotation(b, turn * self.rot[b])


def unit(v):
    return v / np.linalg.norm(v)


def solve_leg(p, side, ankle, pole, foot_orientation):
    hip, knee, foot = [side + x for x in ("UpLeg", "Leg", "Foot")]
    a, b, c = [p.pos[x] for x in (hip, knee, foot)]
    ab, bc = np.linalg.norm(b - a), np.linalg.norm(c - b)
    axis = unit(ankle - a)
    length = np.clip(np.linalg.norm(ankle - a), abs(ab - bc) + 0.001, ab + bc - 0.001)
    ortho = unit((pole - a) - axis * ((pole - a) @ axis))
    along = (ab * ab - bc * bc + length * length) / (2.0 * length)
    joint = a + axis * along + ortho * np.sqrt(max(0.0, ab * ab - along * along))
    p.aim(hip, knee, joint)
    p.aim(knee, foot, a + axis * length)
    p.set_world_rotation(foot, foot_orientation)  # preserve the recorded heel/toe roll


def load(name):
    return json.loads((stage / (name + ".json")).read_text())


def stats(poses):
    d = {}

    def positions(b):
        return np.array([p.pos[b] for p in poses])

    d["hip_bob_cm"] = np.ptp(positions("Hips")[:, 2])
    d["head_bob_cm"] = np.ptp(positions("Head")[:, 2])
    for b in ("ForeArm", "Hand", "Foot"):
        spans = []
        widths = []
        heights = []
        for side in ("Left", "Right"):
            v = positions(side + b)
            rel = v - positions("Hips")
            spans.append(np.ptp(rel[:, 1]))
            widths.append(abs(rel[:, 0]).mean())
            heights.append(np.ptp(v[:, 2]))
        for label, arr in [
            ("fore_aft_span", spans),
            ("lateral_offset", widths),
            ("height_span", heights),
        ]:
            d[b + "_" + label + "_cm"] = np.mean(arr)
    return {k: round(float(v), 2) for k, v in d.items()}


def cut(name):
    run = name == "Run"
    source = load(name)
    orig = [Pose(f) for f in source]

    def series(b):
        return np.array([o.pos[b] for o in orig[:-1]])

    def mean_delta(a, b):
        return (series(a) - series(b)).mean(0)

    center = series("Hips").mean(0)
    torso = (
        "Hips",
        "Spine",
        "Spine1",
        "Spine2",
        "Neck",
        "LeftShoulder",
        "RightShoulder",
    )
    neutral = {
        b: R.from_quat([o.r[b].as_quat() for o in orig[:-1]]).mean() for b in torso
    }
    # Fitting factor also changes the heel's stance travel and therefore the distance per cycle.
    stride = 0.92 if run else 0.86
    ground = {
        b: np.quantile(series(b)[:, 2], 0.12)
        for b in parents
        if b.endswith(("Foot", "ToeBase"))
    }
    result = []
    max_stance_z_error = 0.0
    for frame, o in zip(source, orig):
        p = Pose(frame)
        p.t["Hips"] = (
            center
            + (o.t["Hips"] - center) * [0.62, 0.84, 0.67 if run else 0.60]
            - [0, 0, 1.6]
        )
        for b in torso:
            rest = neutral[b]
            p.r[b] = rest * R.from_rotvec(
                (rest.inv() * o.r[b]).as_rotvec() * (0.73 if run else 0.57)
            )
        p.fk()
        # Lean from the ribcage; a small neck counter keeps the hood from staring at the floor.
        p.set_world_rotation(
            "Spine", R.from_euler("x", -7 if run else -3, degrees=True) * p.rot["Spine"]
        )
        p.set_world_rotation(
            "Neck", R.from_euler("x", 2 if run else 1, degrees=True) * p.rot["Neck"]
        )
        for side, sign in [("Left", 1.0), ("Right", -1.0)]:
            arm, elbow, hand = [side + b for b in ("Arm", "ForeArm", "Hand")]
            thigh, knee, foot, toe = [
                side + b for b in ("UpLeg", "Leg", "Foot", "ToeBase")
            ]
            ankle = o.pos[foot].copy()
            mean = series(foot).mean(0)
            ankle[1] = mean[1] + stride * (ankle[1] - mean[1])
            # Only lower an airborne sole; don't flatten the original heel strike or toe-off.
            clearance = max(
                0.0, min(o.pos[b][2] - ground[b] for b in (foot, toe)) - 1.5
            )
            ankle[2] -= clearance * (0.30 if run else 0.28)
            solve_leg(p, side, ankle, o.pos[knee], o.rot[foot])
            if clearance == 0:
                max_stance_z_error = max(
                    max_stance_z_error, abs(p.pos[foot][2] - o.pos[foot][2])
                )
            # Walk had an expansive arm swing; run was almost frozen in a wide, raised guard.
            # Use opposing knee travel to return a small pendulum to the run (no sine oscillator).
            up_motion = (o.pos[elbow] - o.pos[arm] - mean_delta(elbow, arm))[1]
            fore_motion = (o.pos[hand] - o.pos[elbow] - mean_delta(hand, elbow))[1]
            knee_travel = (o.pos[knee] - o.pos[thigh] - mean_delta(knee, thigh))[1]
            upper_y = (
                (-5.0 + 0.20 * up_motion - 0.38 * knee_travel)
                if run
                else (-3.0 + 0.52 * up_motion)
            )
            lower_y = (
                (16.0 + 0.28 * fore_motion - 0.16 * knee_travel)
                if run
                else (7.0 + 0.48 * fore_motion)
            )
            upper = np.array([sign * (4.3 if run else 4.8), upper_y, -22.0])
            lower = np.array(
                [sign * (-1.2 if run else 2.0), lower_y, -19.0 if run else -23.0]
            )
            p.aim(arm, elbow, p.pos[arm] + upper)
            p.aim(elbow, hand, p.pos[elbow] + lower)
        result.append(p)
    tracks = {}
    for b in parents:
        if not any(
            np.linalg.norm((a.r[b].inv() * z.r[b]).as_rotvec()) > 1e-5
            or np.linalg.norm(a.t[b] - z.t[b]) > 1e-5
            for a, z in zip(orig, result)
        ):
            continue
        qs = R.from_quat([p.r[b].as_quat() for p in result]).as_quat()
        for i in range(1, len(qs)):
            if qs[i] @ qs[i - 1] < 0:
                qs[i] *= -1
        assert (
            abs(qs[0] @ qs[-1]) > 0.99999
            and np.linalg.norm(result[0].t[b] - result[-1].t[b]) < 0.001
        ), "open loop: " + b
        tracks[b] = [
            [p.t[b].tolist(), q.tolist(), f[b][2]]
            for f, p, q in zip(source, result, qs)
        ]
    assert max_stance_z_error < 0.1, max_stance_z_error
    (stage / (name + "-cut.json")).write_text(json.dumps(tracks))
    return {
        "before": stats(orig[:-1]),
        "after": stats(result[:-1]),
        "stance_ankle_max_height_change_cm": round(max_stance_z_error, 5),
        "stance_travel_factor": stride,
    }


if __name__ == "__main__":
    report = {n: cut(n) for n in ("Walk", "Run")}
    # Protect the two different gestures: a less sweeping walk and a run that is NOT
    # a fixed guard. Feet must still cycle, and the head must not be pinned in space.
    walk, run = (report[n]["after"] for n in ("Walk", "Run"))
    assert 15.0 < walk["Hand_fore_aft_span_cm"] < 30.0
    assert (
        run["ForeArm_lateral_offset_cm"] < 28.0 and run["Hand_fore_aft_span_cm"] > 12.0
    )
    assert all(
        2.0 < p["head_bob_cm"] < 6.0 and p["Foot_height_span_cm"] > 9.0
        for p in (walk, run)
    )
    print(json.dumps(report, indent=2))
    (stage / "cut-report.json").write_text(json.dumps(report, indent=2) + "\n")
