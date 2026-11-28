#!/usr/bin/env python3
"""Matched art views from two real packaged morning sessions; no grading or retouching."""
from __future__ import annotations
import argparse, csv, hashlib, json, math
from pathlib import Path
from PIL import Image, ImageStat
from check_package import inspect_log
from make_report import sheet


def load(path: Path, current: bool):
    log=(path/'game.log').read_text(errors='replace')
    if (path/'result.txt').read_text().strip() != 'PASS captured gallery in new game' or 'AshWatch session: new watch' not in log:
        raise ValueError(f'not a completed fresh morning gallery: {path}')
    data=inspect_log(log,assets=current)
    renderer=dict(line.split('=',1) for line in (path/'renderer.txt').read_text().splitlines())
    w,h=map(int,renderer['viewport'].split('x')); poses={}; pics={}
    with (path/'views.csv').open() as f:
        for fields in csv.reader(row for row in f if row.strip() and not row.lstrip().startswith('#')):
            if len(fields)!=8: raise ValueError(f'invalid camera row: {fields}')
            name=fields[0]; pose=list(map(float,fields[1:])); file=path/f'{name}.png'
            if name in poses or not all(map(math.isfinite,pose)) or not 15<pose[-1]<130: raise ValueError(f'bad camera: {fields}')
            with Image.open(file) as im:
                if im.size!=(w,h): raise ValueError(f'unmatched resolution: {file}')
                st=ImageStat.Stat(im.convert('L'));lo,hi=st.extrema[0]
                if hi-lo<=30 or st.stddev[0]<3: raise ValueError(f'blank or failed viewport capture: {file}')
                pics[name]=dict(sha256=hashlib.sha256(file.read_bytes()).hexdigest(), luma_mean=round(st.mean[0],2), luma_std=round(st.stddev[0],2))
            poses[name]=pose
    if len({v['sha256'] for v in pics.values()})!=len(pics): raise ValueError('identical viewports')
    ray_file=path/'raytracing.txt'
    if ray_file.is_file(): rt=dict(line.split('=',1) for line in ray_file.read_text().splitlines())
    elif renderer['projectRayTracing']=='0': rt={'runtimeHWRT':'0','basis':'project permutations disabled'}
    else: raise ValueError(f'missing ray state: {path}')
    return dict(path=str(path.resolve()),renderer=renderer,raytracing=rt,quality=data,cameras=poses,captures=pics)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('before','after','out'): parser.add_argument(arg,type=Path)
    a=parser.parse_args(); b=load(a.before,False); c=load(a.after,True)
    if b['cameras']!=c['cameras']: raise ValueError('cameras or fields of view differ; retake gallery')
    # Record the intentionally different RT path separately; keep shared display controls matched.
    for k in ('viewport','GI','reflections','ShadowQuality','AAQuality','ScreenPercentage','VSync','VolumetricFog'):
        if b['renderer'][k]!=c['renderer'][k]: raise ValueError('different '+k)
    a.out.mkdir(parents=True,exist_ok=True)
    for file,names in {'ridge':[('keep','RIDGE KEEP / ART CAMERA'),('ridge-from-walkway','FROM EAST PARAPET / FIXED EYE HEIGHT')],
        'work-yard':[('court-wide','COURTYARD / GATE APPROACH'),('bench','COOPER WORK AREA'),('well','WELL / ROPE AND TIMBER')],
        'choir':[('nave','NAVE / AISLE'),('lectern','LECTERN / CHANCEL'),('votive','WALL SCONCE / DETAIL')],
        'glass':[('west-window','WEST TRACERY / FROM NAVE'),('west-exterior','WEATHER SIDE / STONE SILHOUETTE')],
        'entrance':[('chapel','WEST DOOR'),('relief','CARVED STONE')],}.items():
        sheet(a.before,a.after,a.out/(file+'.jpg'),names)
    (a.out/'gallery.json').write_text(json.dumps({'scene':'morning, fixed cameras, packaged renderer','before':b,'after':c},indent=2)+'\n')
    print(f'{len(c["cameras"])} matched game views: {a.out}')
if __name__=='__main__': main()
