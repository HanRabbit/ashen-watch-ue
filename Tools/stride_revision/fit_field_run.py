"""Retarget the template's straight unarmed take by stance events, not by copying Euler axes.
All offline target distances in unscaled Warden centimetres. Walk and skin are untouched; the run retains its native finger channels.
"""

from pathlib import Path
import json, sys
import numpy as np
from scipy.interpolate import PchipInterpolator, CubicSpline
from scipy.spatial.transform import Rotation as R

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools/warden"))
from cut_quiet_watch import Pose, solve_leg, unit, parents, load, stats

OUT = ROOT / "Saved/StrideReview"
CYCLE = 222.0
KEYS = 42
frames = json.loads((OUT / "template-jog.json").read_text())["frames"]
times = np.arange(len(frames))
# The source accelerates through three strides. Sample the middle one, from left ball strike to left ball strike.
# Warp the two support intervals to a slower field run. Two brief flights, no heel held down through toe-off.
lookup = PchipInterpolator([0, 0.32, 0.5, 0.82, 1.0], [37.8, 48.2, 57.6, 67.8, 78.3])
span = 40.5
names = [
    "pelvis",
    "head",
    "upperarm_l",
    "upperarm_r",
    "lowerarm_l",
    "lowerarm_r",
    "hand_l",
    "hand_r",
    "thigh_l",
    "thigh_r",
    "calf_l",
    "calf_r",
    "foot_l",
    "foot_r",
    "ball_l",
    "ball_r",
]
origin = np.array([v["root"][0] for v in frames])
spl = {
    k: CubicSpline(times, np.array([v[k][0] for v in frames]) - origin, axis=0)
    for k in names
}


def sample(ph):
    # Periodic overlap of adjacent performances, in-place after removing actual source root travel.
    # Both sides of the seam see the same mixture and first-order motion.
    u = float(lookup(ph))
    w = 0.12
    other = u + span if ph < w else u - span
    mix = (
        0.5 * (1 - np.sin(0.5 * np.pi * min(ph, 1 - ph) / w))
        if ph < w or ph > 1 - w
        else 0.0
    )
    return {k: (1 - mix) * f(u) + mix * f(other) for k, f in spl.items()}


phases = np.arange(KEYS) / KEYS
raw = [sample(ph) for ph in phases]
mean = {k: np.mean([a[k] for a in raw], axis=0) for k in names}
template = load("Run")
old = [Pose(f) for f in template[:-1]]
rest = Pose(template[0])
# Mean twist is native to the hooded mesh; don't copy mannequin joint rolls or its bind axes.
for b in parents:
    rest.r[b] = R.from_quat([p.r[b].as_quat() for p in old]).mean()
rest.fk()
floor = -92.45  # toe-joint resting height measured in this skin; NOT the mesh origin.


def run():
    poses = []
    errors = []
    support = []
    for phase, src in zip(phases, raw):
        p = Pose(template[0])
        p.r = rest.r.copy()
        p.t["Hips"] = np.array([0.8, -1.5, -9.3]) + (src["pelvis"] - mean["pelvis"]) * [
            0.68,
            0.32,
            0.83,
        ]
        p.fk()

        # Transfer counter-rotation and lean against the source hips/shoulders. Keep hood sightline level.
        def yaw(l, r):
            v = src[l] - src[r]
            return np.degrees(np.arctan2(v[1], v[0]))

        hipyaw = yaw("thigh_l", "thigh_r")
        shoulder = yaw("upperarm_l", "upperarm_r")
        p.set_world_rotation(
            "Hips", R.from_euler("z", hipyaw * 0.58, degrees=True) * rest.rot["Hips"]
        )
        p.set_world_rotation(
            "Spine",
            R.from_euler("zx", [(shoulder - hipyaw) * 0.55, -7.0], degrees=True)
            * p.rot["Spine"],
        )
        p.set_world_rotation("Neck", R.from_euler("x", 3, degrees=True) * p.rot["Neck"])
        for side, s, sign in [("Left", "l", 1), ("Right", "r", -1)]:
            hip, knee, foot, toe = [
                side + x for x in ["UpLeg", "Leg", "Foot", "ToeBase"]
            ]
            arm, lower, hand = [side + x for x in ["Arm", "ForeArm", "Hand"]]
            ph = (phase + (0 if s == "l" else 0.5)) % 1.0
            ball = src["ball_" + s]
            sourcefoot = src["foot_" + s]
            # Transfer the toe roll relative to a flat-footed support sample on this SAME skin.
            base = old[2 if s == "l" else 11]
            fv = ball - sourcefoot
            neutral = sample(0.09 if s == "l" else 0.59)
            fn = neutral["ball_" + s] - neutral["foot_" + s]
            pitch = np.arctan2(fv[2], fv[1]) - np.arctan2(fn[2], fn[1])
            rot = R.from_rotvec([pitch * 0.82, 0.0, 0.0]) * base.rot[foot]
            toevec = rot.apply(base.t[toe])
            # In support the ball is stationary in world Y. Smooth the correction into neighbouring swing
            # samples so meeting the pavement doesn't kink the ankle velocity.
            plan = 34.0 - CYCLE * ph
            if ph > 0.80:
                plan = 34.0 + CYCLE * (1.0 - ph)
            sy = (ball[1] - mean["ball_" + s][1]) * 0.63
            ramp = lambda x: (lambda q: q * q * (3 - 2 * q))(np.clip(x, 0, 1))
            weight = (
                1.0
                if ph <= 0.32
                else 1.0 - ramp((ph - 0.32) / 0.15)
                if ph < 0.50
                else ramp((ph - 0.84) / 0.16)
            )
            by = sy * (1 - weight) + weight * plan
            bx = sign * 14.5 + (ball[0] - mean["ball_" + s][0]) * 0.42
            bz = floor + max(0.0, ball[2] - 0.5) * 0.57
            sole = np.array([bx, by, bz])
            ankle = sole - toevec
            pole = p.pos[hip] + np.array([sign * 1.5, 35.0, -32.0])
            solve_leg(p, side, ankle, pole, rot)
            errors.append(np.linalg.norm(p.pos[toe] - sole))
            if ph <= 0.32:
                support.append(np.linalg.norm((p.pos[toe] - sole)[1:]))
            # Retain the actual opposite-arm rhythm, rather than generating an arm trajectory from the knee.
            upper = unit(src["lowerarm_" + s] - src["upperarm_" + s])
            fore = unit(src["hand_" + s] - src["lowerarm_" + s])
            p.aim(
                arm,
                lower,
                p.pos[arm]
                + unit(
                    np.array(
                        [
                            sign * 0.18 + 0.17 * upper[0],
                            upper[1] * 0.53 - 0.10,
                            upper[2] * 0.46 - 0.58,
                        ]
                    )
                ),
            )
            p.aim(
                lower,
                hand,
                p.pos[lower]
                + unit(
                    np.array(
                        [
                            sign * 0.025 + 0.20 * fore[0],
                            fore[1] * 0.54 + 0.28,
                            fore[2] * 0.52 - 0.42,
                        ]
                    )
                ),
            )
        poses.append(p)
    tracks = {}
    for b in parents:
        qs = np.array([p.r[b].as_quat() for p in poses + [poses[0]]])
        for i in range(1, len(qs)):
            if qs[i - 1] @ qs[i] < 0:
                qs[i] *= -1
        tracks[b] = [
            [p.t[b].tolist(), q.tolist(), template[0][b][2]]
            for p, q in zip(poses + [poses[0]], qs)
        ]
    # Seed the full target clip from its existing native hand channels, not the donor skeleton.
    # Re-time the old closed-hand loop as well: changing frame count alone would leave a held tail.
    from scipy.spatial.transform import Slerp

    for b in template[0].keys() - tracks.keys():
        src = np.linspace(0, 1, len(template))
        dst = np.linspace(0, 1, KEYS + 1)
        loc, rot, scale = zip(*(f[b] for f in template))
        qs = Slerp(src, R.from_quat(rot))(dst).as_quat()
        interp = lambda a: np.stack(
            [np.interp(dst, src, c) for c in np.array(a).T], axis=1
        )
        tracks[b] = [
            [t.tolist(), q.tolist(), s.tolist()]
            for t, q, s in zip(interp(loc), qs, interp(scale))
        ]
    # Do not lock an unreachable toe or hide an impossible stretch in the skin.
    report = {
        "cycle_model_cm": CYCLE,
        "support_fraction": 0.32,
        "cycle_keys": KEYS,
        "max_unreachable_cm": float(max(errors)),
        "support_ik_target_error_cm": float(max(support)),
        "pose": stats(poses),
    }
    print(json.dumps(report, indent=2))
    assert max(support) < 0.3 and max(errors) < 2.0, report
    (OUT / "field-run-tracks.json").write_text(json.dumps(tracks))
    (OUT / "fit.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    run()
