"""Verify and export the five review runs from ONE signed cook. No interpolation, grading or retiming."""
import argparse
import csv
import json
import math
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'cinematic_review'))
from check_package import inspect_log
from archive_identity import identity

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('runs',type=Path);parser.add_argument('release',type=Path)
parser.add_argument('--baseline',type=Path,help='old unmodified night stage, same timed observations')
args=parser.parse_args();out=args.release/'Review'; out.mkdir(exist_ok=True)
expected=identity(args.release/'AshenWatch.app'); summary={}
for name,fps,seconds in [('warden',15,12),('stage',15,8),('grey',30,8),('black',30,8),('live',0,0)]:
    src=args.runs/name; assert json.loads((src/'archive-identity.json').read_text())==expected,src
    status=(src/'result.txt').read_text();assert status.startswith('PASS '),status
    log=(src/'game.log').read_text(errors='replace');q=inspect_log(log,require_warden=True)
    assert 'ASH_WARDEN_VIGIL 12.00s' in log and 'TripoGreyHands bones=61' in log and 'tripo-ash-wraith bones=41' in log
    summary[name]={'result':status,**q}
    if name=='live':
        for image in ('live-warning.png','live-repel.png'): assert (src/image).stat().st_size>50000
        continue
    images=sorted((src/'film').glob('*.png')); count=fps*seconds+1
    rows=list(csv.DictReader((src/'poses.csv').open()));assert len(images)==len(rows)==count
    assert all(p.name==f'{i:04}.png' and p.stat().st_size>50000 for i,p in enumerate(images))
    info=summary[name]
    if name=='warden':
        def span(key):
            v=[float(r[key]) for r in rows];return max(v)-min(v)
        yaw0=float(rows[0]['head_yaw']);yaw=[(float(r['head_yaw'])-yaw0+180)%360-180 for r in rows]
        foot=max(span(k) for k in ('left_ankle_z','right_ankle_z'))
        seam=max(abs(float(rows[0][k])-float(rows[-1][k])) for k in rows[0] if k!='time')
        assert max(yaw)-min(yaw)>7 and span('hips_x')>1.5 and foot<.15 and seam<.15,(yaw,foot,seam)
        info.update(head_yaw_range_deg=round(max(yaw)-min(yaw),2),ankle_z_range_cm=round(foot,4),hip_x_range_cm=round(span('hips_x'),2))
    else:
        peak=max(int(r['live_particles']) for r in rows);assert 10<peak<=224;info['peak_particles']=peak
        if name!='black':
            clearance=min(float(r[c]) for r in rows for c in ('grey_L_toe_cm','grey_R_toe_cm') if float(r[c])>=0)
            assert clearance>22;info['grey_min_toe_clearance_cm']=clearance
        for role in (('grey','black') if name=='stage' else (name,)):
            modes=[int(r[role+'_mode']) for r in rows];assert {0,4,5,6}<=set(modes),modes
            # The articulated leading wrist must actually move, not just play over an idle pose.
            def wrist(r):return tuple(float(v) for v in re.findall(r'[XYZ]=(-?[\d.]+)',r[role+'_wrist_cm']))
            k=modes.index(5);strike=max(math.dist(wrist(rows[k-1]),wrist(r)) for r in rows[k:k+max(4,fps//4)])
            assert strike>27,(role,strike);info[role+'_cast_excursion_cm']=round(strike,1)
        if name=='stage' and args.baseline:
            old=list(csv.DictReader((args.baseline/'poses.csv').open()));assert len(old)==len(rows)
            assert all(a[c]==b[c] for a,b in zip(old,rows) for c in ('grey_mode','black_mode'))
            info['same_observation_frames_as_baseline']=True
    subprocess.run(['ffmpeg','-loglevel','error','-y','-framerate',str(fps),'-i',str(src/'film/%04d.png'),
        '-c:v','libx264','-preset','fast','-crf','17','-pix_fmt','yuv420p','-movflags','+faststart',str(out/(name+'.mp4'))],check=True)
    info.update(frames=count,playback_fps=fps)
# One convenient stream for in-app playback. Repeat frames from the 15 fps Warden
# take to 30 fps; do not invent in-between poses. Trim the duplicate end samples.
subprocess.run(['ffmpeg','-loglevel','error','-y','-i',str(out/'warden.mp4'),'-i',str(out/'grey.mp4'),
    '-i',str(out/'black.mp4'),'-filter_complex',
    '[0:v]trim=duration=12,fps=30,setpts=PTS-STARTPTS[a];[1:v]trim=duration=8,setpts=PTS-STARTPTS[b];'
    '[2:v]trim=duration=8,setpts=PTS-STARTPTS[c];[a][b][c]concat=n=3:v=1:a=0[v]',
    '-map','[v]','-c:v','libx264','-crf','17','-preset','fast','-pix_fmt','yuv420p','-movflags','+faststart',
    str(out/'watch-performances.mp4')],check=True)
if args.baseline:
    baseline=args.baseline
    assert (baseline/'result.txt').read_text().startswith('PASS ') and len(list((baseline/'film').glob('*.png')))==121
    subprocess.run(['ffmpeg','-loglevel','error','-y','-framerate','15','-i',str(baseline/'film/%04d.png'),
        '-i',str(out/'stage.mp4'),'-filter_complex','[0:v]scale=960:540[l];[1:v]scale=960:540[r];[l][r]hstack',
        '-c:v','libx264','-crf','17','-preset','fast','-pix_fmt','yuv420p','-movflags','+faststart',
        str(out/'night-before-after.mp4')],check=True)
(out/'verification.json').write_text(json.dumps(summary,indent=2))
print(json.dumps(summary,indent=2))
