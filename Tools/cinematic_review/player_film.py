#!/usr/bin/env python3
"""Verify all fixed-step backbuffer captures on a real courtyard-to-chancel run and encode them without grading."""
import argparse,csv,hashlib,json,math,shutil,subprocess
from pathlib import Path
from PIL import Image,ImageDraw,ImageStat
from check_package import inspect_log

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('run',type=Path);p.add_argument('out',type=Path);a=p.parse_args()
    if not (a.run/'result.txt').read_text().startswith('PASS continuous player camera'): raise ValueError('did not reach the chancel')
    log_data=inspect_log((a.run/'game.log').read_text(errors='replace'))
    base=a.run/'walk-film'; rows=list(csv.DictReader((base/'index.csv').open()));files=sorted((base/'frames').glob('*.png'))
    if len(rows)!=len(files) or not rows or set(r['leg'] for r in rows)!=set(map(str,range(7))): raise ValueError('missing route frames/legs')
    seen_door=False;previous=None;points=[];size=None
    for i,(r,f) in enumerate(zip(rows,files)):
        t=float(r['game_s']);seen_door|=r['door_open']=='1'
        if int(r['frame'])!=i or f.name!=f'{i:05}.png' or r['view_target']!='pawn' or (seen_door and r['door_open']!='1'):raise ValueError(f'frame {i}: unexpected camera/door state')
        if previous is not None and abs(t-previous-1/30)>.0002:raise ValueError(f'frame {i}: not a continuous 30 Hz game clock')
        previous=t
        # Reject truncated captures. Dimensions are expected to equal the actual forced viewport, not the desktop.
        with Image.open(f) as im:
            if size is None:size=im.size
            if im.size!=size:raise ValueError('resolution changed')
            im.verify()
        points.append([float(r[k]) for k in ('x_m','y_m','z_m')])
    if not seen_door or abs(points[-1][1]-.45)>.06 or points[-1][0]<27.4 or int(rows[-1]['aisle_station'])!=6:raise ValueError('wrong final support or aisle')
    if size!=(1280,720): raise ValueError(f'unexpected movie viewport: {size}')
    if not {'lamp_on','lamp_raised','oil'}<=rows[0].keys(): raise ValueError('lantern telemetry absent')
    lamp_checks = {name:sum(1 for r in rows if fn(r)) for name, fn in {
            'moving_raised_frames':lambda r:r['walk']=='1' and r['lamp_raised']=='1',
            'chancel_unlit_frames':lambda r:r['aisle_station']=='6' and r['lamp_on']=='0',
            'chancel_relit_raised_frames':lambda r:r['aisle_station']=='6' and r['lamp_on']=='1' and r['lamp_raised']=='1',
        }.items()}
    if min(lamp_checks.values()) < 10 or rows[-1]['lamp_on']!='1' or rows[-1]['lamp_raised']!='0':raise ValueError('missing real lantern transition: '+str(lamp_checks))
    a.out.mkdir(parents=True,exist_ok=True)
    montage=Image.new('RGB',(3*512,3*317),'#202630');d=ImageDraw.Draw(montage)
    # Station centres rather than cuts: retain the whole movie, including turning and compression/door transitions.
    for cell,(leg,station,label) in enumerate([(0,0,'GATEHOUSE'),(1,0,'YARD'),(2,0,'SPRINT'),(4,0,'CHAPEL DOOR'),(5,0,'CROSS THE THRESHOLD'),(6,2,'SOUTH PASSAGE'),(6,4,'CENTRE AISLE'),(6,5,'CHANCEL'),(6,6,'LECTERN')]):
        ids=[i for i,r in enumerate(rows) if int(r['leg'])==leg and int(r['aisle_station'])==station]; i=ids[len(ids)//2];im=Image.open(files[i]).convert('RGB'); st=ImageStat.Stat(im.convert('L'))
        if st.stddev[0]<3:raise ValueError(f'blank capture at {i}')
        x=(cell%3)*512;y=(cell//3)*317;montage.paste(im.resize((512,288),Image.Resampling.LANCZOS),(x,y));d.text((x+8,y+293),f'{label}  /  {i/30:.1f}s  /  actual player view',fill='#e0e6ec')
    montage.save(a.out/'player-route.jpg',quality=93,subsampling=0)
    binary=shutil.which('ffmpeg');assert binary,'ffmpeg required'
    target=a.out/'player-route.mp4';subprocess.run([binary,'-v','error','-y','-framerate','30','-i',str(base/'frames/%05d.png'),'-an','-c:v','libx264','-crf','19','-preset','fast','-pix_fmt','yuv420p','-movflags','+faststart',str(target)],check=True)
    result={'input_dir':str(a.run.resolve()),'raw_views':len(files),'duration_s':len(files)/30,'recording_fps':30,'viewport':size,'distance_m':round(sum(math.dist(x,y) for x,y in zip(points,points[1:])),2),'door_open_frame':next(i for i,r in enumerate(rows) if r['door_open']=='1'),'final_player_m':points[-1],'engine':log_data,'lantern_input_checks':lamp_checks,'input_index_sha256':hashlib.sha256((base/'index.csv').read_bytes()).hexdigest(),'mp4_sha256':hashlib.sha256(target.read_bytes()).hexdigest(),'timings':'fixed-step recording; never a frame-rate benchmark'}
    (a.out/'player-route.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
if __name__=='__main__':main()
