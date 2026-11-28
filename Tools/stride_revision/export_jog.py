"""Sample the installed UE template in a scratch project; the game never depends on the mannequin."""

import json, os
from pathlib import Path
import unreal as u

seq = u.load_asset("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd")
assert seq
options = u.AnimPoseEvaluationOptions()
options.evaluation_type = u.AnimDataEvalType.RAW
frames = []
for i in range(121):
    pose = seq.get_anim_pose_at_time(seq.get_play_length() * i / 120, options)

    def sample(b):
        t = pose.get_bone_pose(b, u.AnimPoseSpaces.WORLD)
        p = t.translation
        q = t.rotation
        return [[p.x, p.y, p.z], [q.x, q.y, q.z, q.w]]

    frames.append({str(b): sample(b) for b in pose.get_bone_names()})
Path(os.environ["AW_STRIDE_SOURCE"]).write_text(
    json.dumps({"seconds": seq.get_play_length(), "frames": frames})
)
