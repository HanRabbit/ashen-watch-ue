"""Bake a planted 12-second vigil on the exported 52-joint Warden. cm, +Y is forward."""
from pathlib import Path
import json, math, sys
import numpy as np
from scipy.spatial.transform import Rotation as R
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'warden'))
from cut_quiet_watch import Pose, parents, solve_leg, unit

stage=Path(__file__).resolve().parents[2]/'Saved/WatchMotionBake'
rest=json.loads((stage/'rest.json').read_text()); base=Pose(rest)
tracks={b:[] for b in parents}; joints=[]; foot_error=0.

def ease(x):
    x=np.clip(x,0,1); return x*x*x*(x*(x*6-15)+10)

def beat(t,a,b,c,d):
    return ease((t-a)/(b-a))*(1-ease((t-c)/(d-c)))

for i in range(361):
    t=i/30.; w=2*math.pi*t/12; p=Pose(rest)
    # Three breaths in the loop, a short listen to the left, then a much smaller return glance.
    def breath(lag):
        a=3*w-lag+.27*math.sin(w-.2); return .82*math.sin(a)-.18*math.cos(2*a)
    def look(t): return 9.5*beat(t,2.0,3.25,4.55,6.35)-4.0*beat(t,7.4,8.75,9.55,11.15)
    def turn(b,x,y,z): p.set_world_rotation(b,R.from_euler('xyz',[x,y,z],degrees=True)*p.rot[b])
    load=beat(t,.40,2.15,5.75,7.85); b=breath(0); ribs=breath(.18)
    p.t['Hips'] += [-.8+2.55*load, .65+.50*math.sin(w), -1.65+.22*b-.37*load]; p.fk()
    turn('Hips',-1.0,.55*load,-1.5*load)
    turn('Spine',-3.2-.75*b,-1.15*load, .24*look(t-.34))
    turn('Spine2',-.65*ribs,1.7-.55*load,.19*look(t-.19))
    turn('Neck',4.0+.85*breath(.38),-.60*load,.33*look(t))
    turn('Head',1.35+.65*beat(t,3.25,3.85,4.4,5.25),.75*load,.40*look(t+.10))
    for side,sign in [('Left',1),('Right',-1)]:
        foot=side+'Foot'; fixed=base.pos[foot].copy(); fixed[:2]+=[-3. if side=='Left' else -1.0,2.2 if side=='Left' else -1.]
        # Set each sole once. Hips and knees absorb the weight shift, not heel translations.
        rot=R.from_euler('z',12. if side=='Left' else -8.,degrees=True)*base.rot[foot]
        solve_leg(p,side,fixed,base.pos[side+'Leg']+np.array([0,10,0]),rot)
        foot_error=max(foot_error,np.linalg.norm(p.pos[foot]-fixed))
        carry=side=='Right'; turn(side+'Shoulder',.7*ribs,sign*(1.8 if carry else -.3),sign*(1.2+.5*ribs))
        arm,elbow,hand=[side+k for k in ('Arm','ForeArm','Hand')]
        upper=np.array([sign*(4.7 if carry else 3.7),-3.4+.65*breath(.42),-22.])
        lower=np.array([sign*(2.1 if carry else .2),12.5+.45*ribs if carry else 8.2+1.0*load,-22.5])
        p.aim(arm,elbow,p.pos[arm]+upper);p.aim(elbow,hand,p.pos[elbow]+lower)
        # The right grip bears the handle; don't roll the whole hand with every inhale.
        if carry: p.set_world_rotation(hand,R.from_euler('y',-4.+.9*load,degrees=True)*base.rot[hand])
    for bone in parents:
        q=p.r[bone].as_quat(); keys=tracks[bone];
        if keys and np.dot(q,keys[-1][1])<0:q=-q
        keys.append([p.t[bone].tolist(),q.tolist(),rest[bone][2]])
    joints.append([p.pos[b] for b in ('Head','LeftFoot','RightFoot','RightHand','Hips')])
assert foot_error < .03,foot_error
for keys in tracks.values(): assert abs(np.dot(keys[0][1],keys[-1][1]))>.999999 and np.linalg.norm(np.array(keys[0][0])-keys[-1][0])<.0001
coords=np.array(joints);print('peak-to-peak cm (head, feet, wrist, hips)',np.ptp(coords,axis=0).round(2),'sole error',foot_error)
(stage/'vigil.json').write_text(json.dumps(tracks,separators=(',',':')))
