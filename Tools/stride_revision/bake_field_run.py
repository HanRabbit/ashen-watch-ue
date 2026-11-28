"""Write one native clip; AW_FIELD_VERIFY=1 in a fresh process checks compressed playback."""

import json, os, math
from pathlib import Path
import unreal as u

out = Path(u.Paths.project_dir()).resolve() / "Saved/StrideReview"
tracks = json.loads((out / "field-run-tracks.json").read_text())
name = "/Game/ThreePlayable/Characters/WardenLocomotion/AW_WardenFieldRun"
lib = u.EditorAssetLibrary
keys = len(tracks["Hips"])
verify = os.environ.get("AW_FIELD_VERIFY") == "1"
if verify:
    clip = lib.load_asset(name)
    assert clip and abs(clip.get_play_length() - (keys - 1) / 60) < 0.0001
    opts = u.AnimPoseEvaluationOptions()
    opts.evaluation_type = u.AnimDataEvalType.COMPRESSED
    worst = pos = 0.0
    for i in range(keys):
        pose = clip.get_anim_pose_at_frame(i, opts)
        for b, values in tracks.items():
            tr = pose.get_bone_pose(b, u.AnimPoseSpaces.LOCAL)
            q = tr.rotation
            t = tr.translation
            want, r, _ = values[i]
            dot = abs(sum(x * y for x, y in zip([q.x, q.y, q.z, q.w], r)))
            worst = max(worst, math.degrees(2 * math.acos(min(dot, 1.0))))
            pos = max(pos, math.dist(want, [t.x, t.y, t.z]))
    assert worst < 2 and pos < 0.25, (worst, pos)
    (out / "compression.json").write_text(
        json.dumps(
            {
                "sampled_keys": keys,
                "bones": len(tracks),
                "max_rotation_deg": worst,
                "max_translation_cm": pos,
            },
            indent=2,
        )
        + "\n"
    )
else:
    clip = (
        lib.load_asset(name)
        if lib.does_asset_exist(name)
        else lib.duplicate_asset(
            "/Game/ThreePlayable/Characters/WardenLocomotion/AW_PatrolRun", name
        )
    )
    clip.set_editor_property("allow_frame_stripping", False)
    clip.set_editor_property("compression_error_threshold_scale", 0.05)
    controller = clip.controller
    controller.open_bracket("Fit grounded field run", False)
    try:
        controller.set_frame_rate(u.FrameRate(60, 1), False)
        controller.set_number_of_frames(u.FrameNumber(keys - 1), False)
        for bone, vals in tracks.items():
            loc, rot, scale = zip(*vals)
            assert controller.set_bone_track_keys(
                bone,
                [u.Vector(*v) for v in loc],
                [u.Quat(*q) for q in rot],
                [u.Vector(*v) for v in scale],
                False,
            ), bone
        # Sync the inherited 30 Hz platform compression rate to our populated 60 Hz model.
        u.AshAnimationBakeBridge.finish_populating_tracks(clip)
    finally:
        controller.close_bracket(False)
    assert lib.save_loaded_asset(clip, False)
