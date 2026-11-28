"""Assemble matched Metal/Web witnesses; resized and letterbox-cropped only, no regrading.
Usage: python presentation_report.py BEFORE AFTER WEB OUT  (Pillow + ffmpeg required).
"""
import argparse, csv, json, math, statistics, subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageStat


def load_frame(path,size):
    with Image.open(path) as im:
        return ImageOps.fit(im.convert('RGB'),size,method=Image.Resampling.LANCZOS)

def samples(path):
    with path.open() as f:return list(csv.DictReader(f))

def readouts(rows):
    values={}
    for stage in ('walk','sprint'):
        r=[a for a in rows if a['stage']==stage][12:]  # omit 0.4s transition in BOTH runs
        drift=[]
        for a,b in zip(r,r[1:]):
            # Actual ankle bone coordinates, not the planner's stationary target. Not a toe-lock metric.
            drift.append(min(math.hypot(float(a[s+'_x'])-float(b[s+'_x']),float(a[s+'_y'])-float(b[s+'_y'])) for s in ('left','right')))
        values[stage]={'samples':len(drift),'median_quieter_ankle_xy_delta_cm_per_frame':round(statistics.median(drift),3),'speed_mps':round(statistics.median(float(a['speed_mps']) for a in r),3)}
        if 'cadence_hz' in r[0]:values[stage]['median_cycle_hz']=round(statistics.median(float(a['cadence_hz']) for a in r),3)
    return values

def main(before,after,web,out,night=None):
    out.mkdir(parents=True,exist_ok=True)
    fontfile=Path('/System/Library/Fonts/Supplemental/Arial Unicode.ttf')
    font=lambda n:ImageFont.truetype(str(fontfile),n) if fontfile.exists() else ImageFont.truetype('DejaVuSans.ttf',n)
    title=font(25);label=font(18);small=font(16)
    ink='#e9e8e1';muted='#b7c3c9';bg='#171c20'
    def contact(names,paths,filename):
        w,h=600,338;cols=len(paths);gap=3;head=78
        sheet=Image.new('RGB',(cols*w+(cols-1)*gap,head+len(names)*h+(len(names)-1)*gap),bg);dr=ImageDraw.Draw(sheet)
        dr.text((14,6),'ASHEN WATCH   /   黄昏 · 固定机位',font=title,fill=ink)
        for i,(tag,p) in enumerate(paths):dr.text((i*(w+gap)+14,48),tag,font=label,fill=muted)
        for j,n in enumerate(names):
            for i,(_,p) in enumerate(paths):sheet.paste(load_frame(p/(n+'.png'),(w,h)),(i*(w+gap),head+j*(h+gap)))
        sheet.save(out/filename,quality=92,subsampling=0)
    contact(['ref','court'],[('Web 原版',web),('UE 修复前',before),('UE 本版',after)],'courtyard-comparison.jpg')
    contact(['keep','panorama'],[('Web 原版',web),('UE 本版',after)],'distant-comparison.jpg')
    # A tighter crop lets a reviewer inspect individual crowns, not just the skyline.
    trees=Image.new('RGB',(1403,425),bg); dr=ImageDraw.Draw(trees)
    for col,(tag,p) in enumerate([('Web 原版',web),('UE 本版',after)]):
        x=col*703; dr.text((x+14,7),tag+'    /    庭院墙外的林线',font=label,fill=ink)
        trees.paste(load_frame(p/'court.png',(1400,788)).crop((225,32,925,418)),(x,39))
    trees.save(out/'forest-detail.jpg',quality=94,subsampling=0)
    load_frame(after/'follow.png',(1440,810)).save(out/'player-camera.jpg',quality=94)
    if night is not None:
        # Same keep lens, following a real hearth interaction (not a forced sky preset).
        w,h=600,338;pair=Image.new('RGB',(2*w+3,h+42),bg); dr=ImageDraw.Draw(pair)
        for i,(tag,p) in enumerate([('Web 原版 · 夜',web),('UE 本版 · 夜',night)]):
            x=(w+3)*i;dr.text((x+14,8),tag,font=label,fill=ink); pair.paste(load_frame(p/'night-keep.png',(w,h)),(x,42))
        pair.save(out/'night-keep-comparison.jpg',quality=94,subsampling=0)
    r0,r1=samples(before/'motion.csv'),samples(after/'motion.csv');assert len(r0)==len(r1) and len(r1)>120
    for a,b in zip(r0,r1):assert a['stage']==b['stage'] and abs(float(a['time'])-float(b['time']))<.001, 'different input/frame schedules'
    for a,b in zip(r1,r1[1:]):assert abs(float(b['time'])-float(a['time'])-1/30)<.001
    dims=(704,396);size=(1408,464)
    cmd=['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','1408x464','-framerate','30','-i','-','-an','-c:v','libx264','-preset','fast','-crf','19','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'walk-run-comparison.mp4')]
    stages={'idle':'站立','walk':'步行','sprint':'奔跑','stop':'急停','strafe':'侧移','back':'后退','settle':'停稳'}
    with subprocess.Popen(cmd,stdin=subprocess.PIPE) as proc:
        for row in r1[3:]: # first frames are the cut from the locked court witness to the travelling witness
            frame=int(row['frame']);name=f'{frame:04}.png';panel=Image.new('RGB',size,bg);dr=ImageDraw.Draw(panel)
            dr.text((14,8),'UE 修复前',font=label,fill=muted);dr.text((718,8),'UE 本版',font=label,fill=ink)
            for i,p in enumerate((before,after)):panel.paste(load_frame(p/'frames'/name,dims),(dims[0]*i,36))
            dr.text((14,438),'Metal PIE  /  30 Hz 固定步长  /  实际键盘输入 · 侧面跟拍',font=small,fill=muted)
            dr.text((727,437),stages[row['stage']]+'    '+row['speed_mps']+' m/s',font=small,fill=ink)
            proc.stdin.write(panel.tobytes())
        proc.stdin.close();assert proc.wait()==0
    stats={'input':'W -> W+Shift -> release -> D -> S -> release','camera':'2.45m to the side, 55 degree vertical FOV','frames_sampled':len(r1),'Hz':30,'before':readouts(r0),'after':readouts(r1),'web':json.loads((web/'web.json').read_text()),'captures':{'ue_before':before.name,'ue_after':after.name}}
    (out/'measurements.json').write_text(json.dumps(stats,ensure_ascii=False,indent=2)+'\n')
    print(json.dumps({k:stats[k] for k in ('frames_sampled','before','after')},indent=2))
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for field in ('before','after','web','out'):parser.add_argument(field,type=Path)
    parser.add_argument('--night',type=Path,help='Metal gameplay report folder with night-keep.png')
    main(**vars(parser.parse_args()))
