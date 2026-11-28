#!/usr/bin/env python3
"""A same-package forest A/B and a before/after game-camera check; no grading."""
import argparse,csv,hashlib,json,math,re
from pathlib import Path
from PIL import Image,ImageStat,ImageDraw
from check_package import inspect_log

def shot(path, size):
    with Image.open(path) as im:
        if im.size != size: raise ValueError(f'{path}: {im.size} != {size}')
        return im.convert('RGB')

def pair_image(path, items, headings, size=(608,342)):
    w,h=size
    canvas=Image.new('RGB',(2*w,len(items)*(h+23)+24),'#171d21');d=ImageDraw.Draw(canvas)
    for col in range(2):d.text((col*w+8,7),headings[col],fill='white')
    for i,(a,b,label) in enumerate(items):
        y=24+i*(h+23)
        for col,src in enumerate((a,b)):
            im=shot(src,(1280,720));canvas.paste(im.resize(size,Image.Resampling.LANCZOS),(col*w,y));d.text((col*w+8,y+h+4),label,fill='#d8dee4')
    canvas.save(path,quality=93,subsampling=0)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pre','run','out'):p.add_argument(name,type=Path)
    a=p.parse_args();o=a.run;d=a.out;d.mkdir(parents=True,exist_ok=True)
    def raw(mode,r):return (o/mode/(r+'.png'))
    frA=o/'fir-legacy';frB=o/'fir-current';forest_views=['fir-rampart','fir-northwalk','fir-stand-detail']
    log=lambda f:(f/'game.log').read_text(errors='replace')
    assert (frA/'views.csv').read_bytes()==(frB/'views.csv').read_bytes() and (frA/'renderer.txt').read_bytes()==(frB/'renderer.txt').read_bytes() and (frA/'raytracing.txt').read_bytes()==(frB/'raytracing.txt').read_bytes()
    assert 'ASH_STORM_FIR_MOUNTED' not in log(frA) and 'ASH_STORM_FIR_MOUNTED mature_instances=398 total_forest=3200' in log(frB)
    for root in (frA,frB):
        assert (root/'result.txt').read_text().startswith('PASS captured gallery')
        inspect_log(log(root),assets=root==frB)
    pair_image(d/'conifers.jpg',[(frA/(n+'.png'),frB/(n+'.png'),n) for n in forest_views],['SAME BUILD | old branch clusters','SAME BUILD | authored canopy'])
    pair_image(d/'rampart-camera.jpg',[(a.pre/'stairs/ridge-player.png',raw('stairs','ridge-player'),'Playable east walkway / normal third-person camera')],['PREVIOUS | rail crosses the actor','CURRENT | same stance and aim'])
    pair_image(d/'watchman.jpg',[(raw('match-software','watchman-front'),raw('match-software','watchman-back'),'Current playable hood / dusk')],['FRONT','REAR'])
    rt={}
    for mode in ['on','off']:
        r=o/('candle-'+mode);t=log(r);inspect_log(t)
        # Capture the measured inclusive GPU cost (not the total cost of enabling RT).
        gpu=[{'ms':float(m.group(1)),'label':m.group(2).strip()} for line in t.splitlines() if 'RayTracedShadow (INLINE)' in line for m in [re.search(r'([\d.]+) ms ┃\s*(RayTracedShadow \(INLINE\)[^┃]+)',line)] if m]
        assert bool(gpu)==(mode=='on')
        stream=list(csv.DictReader((r/'view-streaming.csv').open()));assert len(stream)==3 and min(int(x['frames_since_cut']) for x in stream)>=48
        rt[mode]={'gpu_profile':gpu,'streaming':stream,'mean_display_luma':{n:round(ImageStat.Stat(shot(r/(n+'.png'),(1280,720)).convert('L')).mean[0],3) for n in ('nave','lectern','votive')}}
    pair_image(d/'choir-rays.jpg',[(raw('candle-off',n),raw('candle-on',n),n) for n in ['nave','votive']],['SAME BUILD | software only','SAME BUILD | one inline shadow'])
    rails={}
    for kind,r in [('before',a.pre/'stairs'),('after',o/'stairs')]:
        row=[s for s in csv.DictReader((r/'stairs.csv').open()) if s['station']=='4' and s['walk_key']=='0'][-1];rails[kind]={k:float(row[k]) for k in ('x_m','z_m','y_m','eye_z_cm','eye_pitch','eye_yaw','boom_m')}
    old,new=rails.values();assert math.hypot(new['x_m']-old['x_m'],new['z_m']-old['z_m'])<.2 and abs(new['eye_pitch']-old['eye_pitch'])<.1 and new['eye_z_cm']>545
    (d/'foreground.json').write_text(json.dumps({'rail':rails,'choir':rt,'forest':{'total_instances':3200,'mature_replacements':398,'source_paths':[str(frA),str(frB)],'view':forest_views}},indent=2)+'\n')
if __name__=='__main__':main()
