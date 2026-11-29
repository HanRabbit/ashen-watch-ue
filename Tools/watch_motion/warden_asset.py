"""UE commandlet: export the fitted rest pose (default), bake or verify the long vigil loop."""
from pathlib import Path
import json, math, os
import unreal as u

folder = Path(u.Paths.project_dir()).resolve() / 'Saved/WatchMotionBake'
folder.mkdir(exist_ok=True)
source = '/Game/ThreePlayable/Characters/VeiledWarden/AW_VeiledWarden/SkeletalMeshes/AW_VeiledWardenIdle'
dest = '/Game/ThreePlayable/Characters/WardenLocomotion/AW_WardenVigil'
seq = u.load_asset(source)
mode = os.environ.get('AW_VIGIL', 'export')
opts = u.AnimPoseEvaluationOptions()
if mode == 'export':
    opts.evaluation_type = u.AnimDataEvalType.RAW
    pose = seq.get_anim_pose_at_frame(0, opts)
    data = {}
    for bone in pose.get_bone_names():
        t = pose.get_bone_pose(bone, u.AnimPoseSpaces.LOCAL)
        v,q,s = t.translation,t.rotation,t.scale3d
        data[str(bone)] = [[v.x,v.y,v.z],[q.x,q.y,q.z,q.w],[s.x,s.y,s.z]]
    (folder/'rest.json').write_text(json.dumps(data))
elif mode in ('bake', 'verify'):
    keys = json.loads((folder/'vigil.json').read_text()); n = len(keys['Hips']) - 1
    asset = u.EditorAssetLibrary
    if mode == 'bake':
        cut = asset.load_asset(dest) if asset.does_asset_exist(dest) else asset.duplicate_asset(source,dest)
        ctrl = cut.controller
        ctrl.open_bracket('Author watch at rest', False)
        try:
            ctrl.set_frame_rate(u.FrameRate(30,1),False)
            ctrl.set_number_of_frames(u.FrameNumber(n),False)
            for bone, frames in keys.items():
                t,q,s = zip(*frames)
                assert ctrl.set_bone_track_keys(bone,[u.Vector(*a) for a in t],[u.Quat(*a) for a in q],
                                                [u.Vector(*a) for a in s],False), bone
        finally:
            ctrl.close_bracket(False)
        assert asset.save_loaded_asset(cut,False)
    else:
        cut = asset.load_asset(dest)
        assert abs(cut.get_play_length()-n/30.) < .001 and cut.get_editor_property('skeleton') == seq.get_editor_property('skeleton')
        opts.evaluation_type = u.AnimDataEvalType.COMPRESSED
        maxerr = 0.
        sampled = {k: [] for k in ('Hips','Head','LeftFoot','RightFoot','LeftToeBase','RightToeBase','RightHand')}
        head_rots = []
        for i in range(0,n+1,3):
            pose = cut.get_anim_pose_at_frame(i,opts)
            for bone,frames in sampled.items():
                t = pose.get_bone_pose(bone,u.AnimPoseSpaces.WORLD)
                v,q=t.translation,t.rotation
                frames.append((v.x,v.y,v.z))
                if bone=='Head': head_rots.append((q.x,q.y,q.z,q.w))
            for bone,track in keys.items():
                t = pose.get_bone_pose(bone,u.AnimPoseSpaces.LOCAL); q=t.rotation
                maxerr=max(maxerr,math.degrees(2*math.acos(min(1.,abs(sum(a*b for a,b in zip(track[i][1],(q.x,q.y,q.z,q.w))))))))
                assert math.dist(track[i][0],(t.translation.x,t.translation.y,t.translation.z))<.15
        assert maxerr < 2.,maxerr
        excursions = {b:max(math.dist(track[0],v) for v in track) for b,track in sampled.items()}
        arc=max(math.degrees(2*math.acos(min(1.,abs(sum(a*b for a,b in zip(head_rots[0],q)))))) for q in head_rots)
        assert arc > 7 and excursions['Hips'] > 1.8, (arc,excursions)
        assert max(excursions[k] for k in ('LeftFoot','RightFoot','LeftToeBase','RightToeBase')) < .25, excursions
        assert all(math.dist(track[0],track[-1])<.1 for track in sampled.values()), 'visible loop seam'
        print('ASH_VIGIL_COMPRESSED',cut.get_play_length(),maxerr,arc,excursions)
else:
    raise ValueError(mode)
