"""Create ungraded, same-camera A/B plates from a completed textile/interiors review."""
import argparse
import json
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'Tools/cinematic_review'))
from check_package import inspect_log


def read_json(p):
    return json.loads(p.read_text(encoding='utf-8-sig'))


def font(size, bold=False):
    p = Path('/System/Library/Fonts/Supplemental') / ('Arial Bold.ttf' if bold else 'Arial.ttf')
    return ImageFont.truetype(str(p), size) if p.exists() else ImageFont.load_default()


def sheet(out, title, rows):
    w, pad, gap = 584, 20, 12
    canvas = Image.new('RGB', (2*w+2*pad+gap, 130+sum(45+h for _,_,_,h in rows)), '#191b1c')
    draw=ImageDraw.Draw(canvas)
    draw.text((pad,15), title, font=font(29,True), fill='#eee9df')
    for i,s in enumerate(['BEFORE','AFTER']):
        draw.text((pad+i*(w+gap),67),s,font=font(17,True),fill='#c9b28f')
    y=100
    for caption, files, box, h in rows:
        frames=[Image.open(f).convert('RGB') for f in files]; assert frames[0].size==frames[1].size
        for i,im in enumerate(frames):
            if box: im=im.crop(box)
            # Exactly the same rectangle and scale on both sides; no gamma, sharpening or gain.
            im=im.resize((w,h),Image.Resampling.LANCZOS)
            canvas.paste(im,(pad+i*(w+gap),y))
        draw.text((pad,y+h+9),caption,font=font(17),fill='#d0d0cb');y+=h+45
    canvas.save(out,quality=95,subsampling=0)


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('run',type=Path);p.add_argument('output',type=Path);args=p.parse_args()
    r=args.run.resolve(); out=args.output;out.mkdir(parents=True,exist_ok=True)
    pair=[r/'before',r/'after']; a,b=pair
    for name in ('views.csv','renderer.txt'): assert (a/name).read_bytes()==(b/name).read_bytes(),name
    assert all((d/'result.txt').read_text().startswith('PASS') for d in pair)
    views=[s.split(',')[0] for s in (b/'views.csv').read_text().splitlines() if s and not s.startswith('#')]
    assert all((d/(s+'.png')).is_file() for d in pair for s in views)
    lamps=[Path((r/f'lamp-{d.name}.log').read_text().splitlines()[0].split(': ',1)[1]) for d in pair]
    lamp_checks=[read_json(d/'lantern_analysis.json')['checks'] for d in lamps];assert all(len(c)>0 and all(x['ok'] for x in c) for c in lamp_checks)
    def img(s):return [d/(s+'.png') for d in pair]
    def lamp(s):return [d/'stills'/(s+'.png') for d in lamps]
    sheet(out/'cloth-and-lantern.jpg','The watchman  /  Cloth and lamplight',[
        ('Raised lantern  /  Dusk, actual right-mouse hold in Metal PIE',lamp('04_rmb_raised'),(790,144,1966,1320),584),
        ('Mantle and mended hem  /  Morning, packaged game',img('warden-back'),(345,167,910,591),438),
    ])
    sheet(out/'rooms.jpg','Sheltered stone  /  Fire and candlelight',[
        ('Gatehouse hearth  /  The bright rectangle beneath the pot is gone',img('hearth'),None,329),
        ('Choir lectern  /  Grazing light on lime, worn faces and recessed joints',img('lectern'),None,329),
    ])
    smoke_dir=Path((r/'smoke.log').read_text().splitlines()[0].split(': ',1)[1])/'route'
    assert (smoke_dir/'result.txt').read_text().startswith('PASS')
    identity=read_json(b/'archive-identity.json');assert identity==read_json(smoke_dir/'archive-identity.json')
    report_path=Path(re.search(r'\d+ tests passed: (.+/index.json)',(r/'tests.log').read_text())[1]); tests=read_json(report_path)['tests'];assert tests and all(t['state']=='Success' for t in tests)
    roi=(1470,985,1620,1180)  # Front-facing tippet at the right of the lantern; excludes glass, skin and flame.
    quant=[]
    for f in lamp('04_rmb_raised'):
        arr=np.asarray(Image.open(f).crop(roi).convert('RGB'),dtype=float); l=arr @ np.array([.2126,.7152,.0722]);quant.append({f'p{q}':round(float(np.percentile(l,q)),2) for q in (10,50,95)})
    log=(b/'game.log').read_text(errors='replace');keys=('ASH_SHELTERED_STONE','ASH_WARDEN_SURFACE','ASH_SOFT_PRACTICALS','ASH_CHIMNEY_GLASS_PROFILE','ASH_INTERIOR_HISTORY','ASH_FUEL_BED')
    markers=[next(s[s.index(k):] for s in log.splitlines() if k in s) for k in keys]
    evidence={'scene':'ThreePlayable', 'raw_capture_directories':[str(d.relative_to(ROOT)) for d in pair], 'archive_identity':{'before':read_json(a/'archive-identity.json'),'after':identity},'shots':views,'renderer':(b/'renderer.txt').read_text().splitlines(), 'runtime_mounts':markers, 'gallery_log_check':inspect_log(log,require_warden=True), 'packaged_walk':{'directory':str(smoke_dir.relative_to(ROOT)),'result':(smoke_dir/'result.txt').read_text(),'log_check':inspect_log((smoke_dir/'game.log').read_text(errors='replace'),require_warden=True)}, 'automation':{'report':str(report_path.relative_to(ROOT)),'passed':len(tests)}, 'dusk_input_fixture':{'directories':[str(d.relative_to(ROOT)) for d in lamps],'checks_passed':list(map(len,lamp_checks)),'view':'04_rmb_raised','crop':roi,'display_luma_8bit_before_after':quant,'note':'Same screenshot crop, ungraded display values; not scene luminance or a penumbra measurement.'}}
    (out/'run.json').write_text(json.dumps(evidence,indent=2)+'\n');print(evidence['dusk_input_fixture'])

if __name__=='__main__': main()
