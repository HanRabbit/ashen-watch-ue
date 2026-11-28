import bpy, re, math, json, os
from pathlib import Path
from mathutils import Quaternion, Vector

HUNTER = Path(os.environ.get('AW_HUNTER_GLB', '/tmp/aw-clean/public/models/characters/hunter.glb'))
MOTION = Path(os.environ.get('AW_WATCHMAN_MOTION', '/tmp/aw-clean/src/render/baked/watchmanMotionData.ts'))
OUT = Path(os.environ.get('AW_HUNTER_GAIT_OUT', Path(__file__).resolve().parent / 'character_generated' / 'hunter_gait.glb'))
OUT.parent.mkdir(parents=True, exist_ok=True)

names = ['hips','head','neck','armL','foreArmL','handL','upLegL','legL','footL','toeL','armR','foreArmR','handR','upLegR','legR','footR','toeR']
source = MOTION.read_text()
arrays = []
for match in re.finditer(r'new Int16Array\(\[(.*?)\]\)', source, re.S):
    arrays.append([int(x) for x in re.findall(r'-?\d+', match.group(1))])
if len(arrays) != 3 or any(len(a) != 64 * len(names) * 3 for a in arrays):
    raise RuntimeError('Unexpected watchmanMotionData.ts layout')

def sample(clip, phase, joint):
    f = (phase % 1.0) * 64.0
    i = int(math.floor(f))
    t = f - i
    a = (i % 64) * len(names) + joint
    b = ((i + 1) % 64) * len(names) + joint
    data = arrays[clip]
    return [data[a*3+k] * (1.0 - t) + data[b*3+k] * t for k in range(3)]

def sagittal(a, b):
    # canonical source frame: +X right, +Y up, +Z forward. +angle = forward.
    return math.atan2(b[2] - a[2], -(b[1] - a[1]))

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(HUNTER))
scene = bpy.context.scene
scene.render.fps = 30
arm = next(o for o in bpy.context.scene.objects if o.type == 'ARMATURE')
mesh = next(o for o in bpy.context.scene.objects if o.type == 'MESH' and o.name != 'Icosphere')


def evaluated_mesh_bounds(obj):
    dg = bpy.context.evaluated_depsgraph_get()
    eo = obj.evaluated_get(dg)
    evaluated = eo.to_mesh()
    pts = [eo.matrix_world @ v.co for v in evaluated.vertices]
    eo.to_mesh_clear()
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    return lo, hi


# Bake a directly usable 175 cm asset. The original GLB has a 100x armature
# ancestor; leaving that in place makes UE's skeletal bounds and the additive
# cloak disagree by metres. Normalize the exported hierarchy once at the source.
lo, hi = evaluated_mesh_bounds(mesh)
uniform_scale = 1.75 / (hi.z - lo.z)
for obj in bpy.context.scene.objects:
    if obj.parent is None:
        obj.scale *= uniform_scale
bpy.context.view_layer.update()
lo, hi = evaluated_mesh_bounds(mesh)
for obj in bpy.context.scene.objects:
    if obj.parent is None:
        obj.location += Vector((-(lo.x + hi.x) * 0.5, -(lo.y + hi.y) * 0.5, -lo.z))
bpy.context.view_layer.update()
print('NORMALIZED', uniform_scale, tuple(round(v, 5) for v in evaluated_mesh_bounds(mesh)[0]), tuple(round(v, 5) for v in evaluated_mesh_bounds(mesh)[1]))

idle = bpy.data.actions.get('Idle') or arm.animation_data.action
if idle is None:
    raise RuntimeError('Hunter Idle action missing')
arm.animation_data_create()
arm.animation_data.action = idle
scene.frame_set(0)
bpy.context.view_layer.update()
base = {}
for pb in arm.pose.bones:
    pb.rotation_mode = 'QUATERNION'
    base[pb.name] = (pb.rotation_quaternion.copy(), pb.location.copy(), pb.scale.copy())

def find_bone(needle):
    for b in arm.data.bones:
        if needle in b.name:
            return b.name
    raise RuntimeError('Missing bone ' + needle)

B = {
    'hips': find_bone('Hips'),
    'spine': find_bone('Spine_'),
    'spine1': find_bone('Spine1'),
    'spine2': find_bone('Spine2'),
    'neck': find_bone('Neck'),
    'head': find_bone('Head_'),
    'upLegL': find_bone('LeftUpLeg'), 'upLegR': find_bone('RightUpLeg'),
    'legL': find_bone('LeftLeg_'), 'legR': find_bone('RightLeg_'),
    'footL': find_bone('LeftFoot'), 'footR': find_bone('RightFoot'),
    'armL': find_bone('LeftArm_'), 'armR': find_bone('RightArm_'),
    'foreArmL': find_bone('LeftForeArm'), 'foreArmR': find_bone('RightForeArm'),
}
J = {n:i for i,n in enumerate(names)}
CLIPS = [
    # name, source index, duration seconds, loop frames (intervals + duplicate end)
    ('AW_Watchman_Walk', 0, 1.3333333, 40, 0.78),
    ('AW_Watchman_Jog', 1, 0.9333333, 28, 0.88),
    ('AW_Watchman_Sprint', 2, 0.6666667, 20, 1.0),
]

def reset_pose():
    for pb in arm.pose.bones:
        q, loc, scale = base[pb.name]
        pb.rotation_quaternion = q.copy()
        pb.location = loc.copy()
        pb.scale = scale.copy()

def add_local_x(name, angle):
    pb = arm.pose.bones[name]
    pb.rotation_quaternion = pb.rotation_quaternion @ Quaternion((1.0, 0.0, 0.0), angle)

def key_all(frame):
    for pb in arm.pose.bones:
        pb.keyframe_insert('rotation_quaternion', frame=frame, group=pb.name)
        if pb.name == B['hips']:
            pb.keyframe_insert('location', frame=frame, group=pb.name)
        pb.keyframe_insert('scale', frame=frame, group=pb.name)

for action_name, clip, duration, intervals, gain in CLIPS:
    action = bpy.data.actions.new(action_name)
    action.use_fake_user = True
    arm.animation_data.action = action
    for frame in range(intervals + 1):
        phase = frame / intervals
        reset_pose()
        leg = {}
        for side, up, lower, foot, toe in [
            ('L', 'upLegL', 'legL', 'footL', 'toeL'),
            ('R', 'upLegR', 'legR', 'footR', 'toeR')]:
            hip = sample(clip, phase, J[up])
            knee = sample(clip, phase, J[lower])
            ankle = sample(clip, phase, J[foot])
            toe_p = sample(clip, phase, J[toe])
            upper = sagittal(hip, knee)
            calf_abs = sagittal(knee, ankle)
            lower_rel = max(-1.75, min(0.22, calf_abs - upper))
            # Keep the original source's alternating thigh/knee trajectories but
            # add a small amount of Hunter proportion compensation.
            add_local_x(B[up], upper * gain)
            add_local_x(B['leg' + side], lower_rel * (0.92 if side == 'L' else 0.96))
            leg[side] = (upper, lower_rel)
        # Upper body follows the same gait phase. These are additive on the
        # source Idle pose so the arms do not return to the imported T-pose.
        swing = math.sin(phase * math.tau)
        add_local_x(B['armL'], swing * 0.13 * gain)
        add_local_x(B['armR'], -swing * 0.09 * gain)
        arm.pose.bones[B['spine']].rotation_quaternion = (
            arm.pose.bones[B['spine']].rotation_quaternion
            @ Quaternion((0.0, 0.0, 1.0), math.sin(phase * math.tau) * 0.018 * gain))
        arm.pose.bones[B['spine1']].rotation_quaternion = (
            arm.pose.bones[B['spine1']].rotation_quaternion
            @ Quaternion((1.0, 0.0, 0.0), -0.035 * gain))
        key_all(frame)
    print('BAKED', action_name, 'frames', intervals + 1, 'duration', duration, 'leg', leg)

# Restore Idle for the exported bind/default pose.
arm.animation_data.action = idle
scene.frame_set(0)

for o in bpy.context.scene.objects:
    o.select_set(True)
bpy.ops.export_scene.gltf(
    filepath=str(OUT),
    export_format='GLB',
    use_selection=True,
    export_apply=False,
    export_yup=True,
    export_animations=True,
    export_animation_mode='ACTIONS',
    export_nla_strips=False,
    export_bake_animation=True,
    export_force_sampling=True,
    export_frame_range=False,
    export_anim_slide_to_zero=True,
    export_optimize_animation_size=False,
)
print('EXPORTED', OUT)
