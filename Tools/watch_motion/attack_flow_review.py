"""Compare full, uninterrupted Tripo casts captured by -AshReviewFullRecover."""
import argparse
import csv
import json
import math
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'cinematic_review'))
from archive_identity import identity
from check_package import inspect_log


def encode(args, output):
    subprocess.run(['ffmpeg','-nostdin','-loglevel','error','-y',*args,'-an','-c:v','libx264',
                    '-pix_fmt','yuv420p','-preset','fast','-crf','17','-movflags','+faststart',str(output)],check=True)


if __name__=='__main__':
    arg=argparse.ArgumentParser(description=__doc__)
    arg.add_argument('run',type=Path);arg.add_argument('release',type=Path)
    a=arg.parse_args(); review=a.release/'Review';review.mkdir(exist_ok=True)
    measures={}; note={}; expected={'old':identity(a.run/'baseline-build/AshenWatch.app'),'final':identity(a.release/'AshenWatch.app')}
    assert expected['old']!=expected['final']
    for role in ('grey','black'):
        modes=[]; travel=[]; films=[]
        for version in ('old','final'):
            src=a.run/version/role
            assert json.loads((src/'archive-identity.json').read_text())==expected[version]
            assert (src/'result.txt').read_text().startswith('PASS ')
            log=(src/'game.log').read_text(errors='replace');inspect_log(log,require_warden=True)
            assert 'Called \'SetManualPhase Dusk 40 0\'' in log and '-AshReviewFullRecover' in log
            rows=list(csv.DictReader((src/'poses.csv').open())); frames=sorted((src/'film').glob('*.png'))
            assert len(rows)==len(frames)==241 and all(p.name==f'{i:04}.png' for i,p in enumerate(frames))
            seq=[int(r[role+'_mode']) for r in rows];modes.append(seq)
            wrist=[tuple(map(float,re.findall(r'[XYZ]=(-?[\d.]+)',r[role+'_wrist_cm']))) for r,m in zip(rows,seq) if m==5]
            assert len(wrist)==(48 if role=='grey' else 54) and seq.count(6)==0
            latter=wrist[len(wrist)//2:];travel.append(sum(math.dist(x,y) for x,y in zip(latter,latter[1:])))
            films.append(str(src/'film/%04d.png'))
        assert modes[0]==modes[1] and travel[1]>travel[0]+9., (role,travel)
        measures[role]={'recovery_frames_at_30fps':len(wrist),'lead_wrist_late_path_cm_old_new':[round(v,2) for v in travel]}
        encode(['-framerate','30','-i',films[1],'-t','8'],review/(role+'.mp4'))
        encode(['-framerate','30','-i',films[0],'-framerate','30','-i',films[1],'-filter_complex',
                '[0:v]scale=960:540[l];[1:v]scale=960:540[r];[l][r]hstack','-t','8'],review/(role+'-AB.mp4'))
    for name in ('live','evade'):
        src=a.run/'final'/name; assert json.loads((src/'archive-identity.json').read_text())==expected['final']
        note[name]=(src/'result.txt').read_text(); assert note[name].startswith('PASS ')
        inspect_log((src/'game.log').read_text(errors='replace'),require_warden=True)
    for suffix,name in [('', 'attack-flow'),('-AB','before-after')]:
        encode(['-i',str(review/('grey'+suffix+'.mp4')),'-i',str(review/('black'+suffix+'.mp4')),
                '-filter_complex','[0:v][1:v]concat=n=2:v=1:a=0'],review/(name+'.mp4'))
    (review/'measurements.json').write_text(json.dumps({'study':measures,'normal_encounters':note},ensure_ascii=False,indent=2))
    print(measures,note)
