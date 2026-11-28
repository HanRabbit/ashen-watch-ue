#!/usr/bin/env python3
"""Compare two *packaged* route runs. No colour/exposure processing, only resize for sheets."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path
from statistics import mean, median
from check_package import inspect_log
from PIL import Image, ImageDraw, ImageFont, ImageStat


def timings(samples):
    if not samples or any(not math.isfinite(s) or s <= 0 for s in samples):
        raise ValueError('empty/invalid frame time')
    ordered = sorted(samples)
    q = lambda f: ordered[math.ceil(f * len(ordered)) - 1]
    tail = ordered[-math.ceil(.01 * len(ordered)):]
    return dict(frames=len(samples), mean_ms=round(mean(samples), 3), p50_ms=round(median(samples), 3),
                p95_ms=round(q(.95), 3), p99_ms=round(q(.99), 3), mean_fps=round(1000/mean(samples), 2),
                one_percent_low_fps=round(1000/mean(tail), 2), over_33ms=sum(t > 1000/30 for t in samples))


def read(root):
    result = (root/'result.txt').read_text(); log=(root/'game.log').read_text(errors='replace')
    if not result.startswith('PASS ') or 'Game engine shut down' not in log or 'restored dusk;' not in log:
        raise ValueError(f'incomplete run: {root}')
    warnings=inspect_log(log, assets=False)
    renderer=dict(line.split('=',1) for line in (root/'renderer.txt').read_text().splitlines())
    frames=list(csv.DictReader((root/'frames.csv').open())); legs=[int(row['leg']) for row in frames]
    if set(legs)!=set(range(6)) or legs!=sorted(legs) or float(frames[0]['z_m'])>0 or float(frames[-1]['x_m'])<14.4:
        raise ValueError(f'incomplete route: {root}')
    captures={}
    for name in ('follow','well','coping','chapel','relief','court'):
        path = root/(name+'.png')
        with Image.open(path) as im:
            if im.size!=tuple(map(int,renderer['viewport'].split('x'))) or max(ImageStat.Stat(im.convert('RGB')).stddev)<3:
                raise ValueError(f'bad viewport readback: {path}')
        captures[name]=hashlib.sha256(path.read_bytes()).hexdigest()
    if len(set(captures.values()))!=len(captures): raise ValueError('duplicate screenshots')
    gpu=[float(r['gpu_ms']) for r in frames]; wall=[float(r['wall_ms']) for r in frames]
    rt_file=root/'raytracing.txt'
    rt=dict(line.split('=',1) for line in rt_file.read_text().splitlines()) if rt_file.exists() else {}
    if 'runtimeHWRT' not in rt:
        if renderer['projectRayTracing']!='0': raise ValueError('runtime ray tracing not measured: '+str(root))
        rt={'runtimeHWRT':'0','basis':'project compiled without ray tracing'}
    return dict(raw_path=str(root.resolve()), result=result, renderer=renderer, raytracing=rt, wall=timings(wall),
                gpu=timings(gpu) if all(g>0 for g in gpu) else None,
                per_leg_wall={str(i):timings([w for w,l in zip(wall,legs) if l==i]) for i in range(6)},
                vsm_queue_warnings=warnings['vsm_queue_warnings'],
                capture_sha256=captures)


def sheet(before,after,out,names):
    w,h=720,405
    canvas=Image.new('RGB',(2*w,len(names)*(h+23)+32),'#181d21'); draw=ImageDraw.Draw(canvas)
    try: font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',16)
    except OSError: font=ImageFont.load_default()
    for col,(title,root) in enumerate((('PREVIOUS BUILD',before),('CURRENT BUILD',after))):
        draw.text((col*w+9,7),title,fill='white',font=font)
        for i,(name,label) in enumerate(names):
            y=32+i*(h+23); im=Image.open(root/(name+'.png')).convert('RGB'); im.thumbnail((w,h),Image.Resampling.LANCZOS)
            canvas.paste(im,(col*w,y)); draw.text((col*w+9,y+h+2),label,fill='#dce5e8',font=font)
    canvas.save(out,quality=91,subsampling=0)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__); [p.add_argument(k,type=Path) for k in ('before','after','out')]; args=p.parse_args()
    a,b=read(args.before),read(args.after)
    inspect_log((args.after/'game.log').read_text(errors='replace'))
    for k in ('viewport','GI','reflections','VolumetricFog','ShadowQuality','AAQuality','ScreenPercentage','VSync'):
        if a['renderer'][k]!=b['renderer'][k]: raise ValueError('different renderer condition: '+k)
    if a['raytracing']['runtimeHWRT']!=b['raytracing']['runtimeHWRT']:
        raise ValueError('different *active* ray tracing paths; use a matched pair and report the optional tier separately')
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/'route.json').write_text(json.dumps({'before':a,'after':b},indent=2)+'\n')
    sheet(args.before,args.after,args.out/'well.jpg',[('well','COURTYARD WELL'),('coping','TIMBER / STONE DETAIL')]); sheet(args.before,args.after,args.out/'chapel.jpg',[('chapel','CHAPEL THRESHOLD'),('court','COURT / WEST FACADE')]);
    for n in ('follow','relief'):
        im=Image.open(args.after/(n+'.png')).convert('RGB'); im.save(args.out/(n+'.jpg'),quality=94,subsampling=0)
    print('Before:',a['wall'],'After:',b['wall'])
