"""UE editor bake bridge. Export the original local tracks, or apply a cut to two new clips.
AW_QUIET_BAKE=1 selects apply. Source assets, skeleton and skin stay untouched.
"""

import json
import math
import os
from pathlib import Path

import unreal as u

root = Path(u.Paths.project_dir()).resolve()
stage = root / "Saved/QuietWatchBake"
stage.mkdir(exist_ok=True)
rig = "/Game/ThreePlayable/Characters/VeiledWarden/AW_VeiledWarden/SkeletalMeshes/AW_VeiledWarden"
folder = "/Game/ThreePlayable/Characters/WardenLocomotion/"
lib = u.EditorAssetLibrary
apply = os.environ.get("AW_QUIET_BAKE") == "1"
verify = os.environ.get("AW_QUIET_VERIFY") == "1"
assert not (verify and apply)
verification = {}


def unpack(tr):
    v, q, s = tr.translation, tr.rotation, tr.scale3d
    return [[v.x, v.y, v.z], [q.x, q.y, q.z, q.w], [s.x, s.y, s.z]]


for name in ("Walk", "Run"):
    seq = u.load_asset(rig + name)
    dst = folder + "AW_Patrol" + name
    if verify:
        # Reload the compressed cut in a new editor process, not the controller's live preview.
        cut = lib.load_asset(dst)
        options = u.AnimPoseEvaluationOptions()
        options.evaluation_type = u.AnimDataEvalType.COMPRESSED
        tracks = json.loads((stage / (name + "-cut.json")).read_text())
        worst_t, worst_r = 0.0, 0.0
        for i in range(round(seq.get_play_length() * 30) + 1):
            pose = cut.get_anim_pose_at_frame(i, options)
            for b, keys in tracks.items():
                t, q, _ = unpack(pose.get_bone_pose(b, u.AnimPoseSpaces.LOCAL))
                want_t, want_q, _ = keys[i]
                dot = abs(sum(a * c for a, c in zip(q, want_q)))
                worst_t = max(worst_t, math.dist(t, want_t))
                worst_r = max(worst_r, math.degrees(2.0 * math.acos(min(1.0, dot))))
        verification[name] = {
            "max_local_position_error_cm": worst_t,
            "max_local_rotation_error_deg": worst_r,
        }
        assert worst_t < 0.25 and worst_r < 2.0, (name, verification[name])
    elif not apply:
        options = u.AnimPoseEvaluationOptions()
        options.evaluation_type = u.AnimDataEvalType.RAW
        n = round(seq.get_play_length() * 30) + 1
        frames = []
        for frame in range(n):
            pose = seq.get_anim_pose_at_frame(frame, options)
            bones = pose.get_bone_names()
            frames.append(
                {
                    str(b): unpack(pose.get_bone_pose(b, u.AnimPoseSpaces.LOCAL))
                    for b in bones
                }
            )
        (stage / (name + ".json")).write_text(json.dumps(frames))
    else:
        tracks = json.loads((stage / (name + "-cut.json")).read_text())
        cut = (
            lib.load_asset(dst)
            if lib.does_asset_exist(dst)
            else lib.duplicate_asset(rig + name, dst)
        )
        assert cut and cut.get_editor_property("skeleton") == seq.get_editor_property(
            "skeleton"
        )
        ctrl = cut.controller
        ctrl.open_bracket("Fit quiet patrol performance", False)
        try:
            for bone, keys in tracks.items():
                p, r, s = zip(*keys)
                assert ctrl.set_bone_track_keys(
                    bone,
                    [u.Vector(*v) for v in p],
                    [u.Quat(*q) for q in r],
                    [u.Vector(*v) for v in s],
                    False,
                ), bone
        finally:
            ctrl.close_bracket(False)
        assert lib.save_loaded_asset(cut, False), dst
        print("ASH_PATROL_BAKED", dst, len(tracks))

if verify:
    (stage / "compressed-verify.json").write_text(
        json.dumps(verification, indent=2) + "\n"
    )
