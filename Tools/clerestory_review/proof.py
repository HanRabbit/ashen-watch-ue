"""Generate the compact gallery and verify the release evidence, without grading the stills."""
import argparse,csv,json,re
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont

def report(run,docs,suite):
    cases={'morning':'before','midday':'before-midday','night':None}
    old={k:(run/v if v else run.parent/'VesperReview/final-night') for k,v in cases.items()}
    for mode in cases:
        for src in (old[mode],run/('final-'+mode)):
            log=(src/'game.log').read_text(errors='replace');assert (src/'result.txt').read_text().startswith('PASS ')
            if mode=='midday':assert re.search(r"Called 'SetManualPhase Day 180 0'.*\(1 succeeded\)",log)
            rows=list(csv.DictReader((src/'view-streaming.csv').open()))
            for r in (rows[-4:] if mode=='night' else rows):assert int(r['day_phase'])==(3 if mode=='night' else 0),mode
    data={m:json.loads((docs/m/'luma.json').read_text())['views'] for m in cases}
    for m in ('morning','midday'):
        prev,curr=(data[m]['nave'][k] for k in ('before','after'))
        assert .40 < curr['mean']/prev['mean'] < .85,(m,curr['mean'],prev['mean'])
        # The morning shaft crosses the right aisle; at the steeper midday angle
        # the original plate shows it on the centre pier, not the same flags.
        key_region='lit_paving' if m=='morning' else 'column_face'
        assert curr[key_region]['p50']>45 and curr[key_region]['p50']>curr['unlit_stair']['p50']+36
        assert abs(data[m]['home']['before']['mean']-data[m]['home']['after']['mean'])<5
    for k in ('home','nave','court'):assert abs(data['night'][k]['before']['mean']-data['night'][k]['after']['mean'])<4,k
    assert (run/'final-walk/result.txt').read_text().startswith('PASS opened chapel door, crossed threshold on foot')
    package=(run/'package-3.log').read_text(errors='replace');assert 'BUILD SUCCESSFUL' in package and not re.search(r'Failed to compile Material|Default Material will be used',package,re.I)
    s=json.loads(suite.read_text(encoding='utf-8-sig'));assert s['failed']==s['notRun']==0 and all(t['state']=='Success' for t in s['tests'])
    verification={'automation':{k:s[k] for k in ('succeeded','succeededWithWarnings','failed','notRun')},'archive':json.loads((docs/'delivery.json').read_text())['zip_sha256'],'walk':(run/'final-walk/result.txt').read_text(),'mean_luma_before_after':{m:{k:[r['before']['mean'],r['after']['mean']] for k,r in v.items()}for m,v in data.items()}}
    (docs/'verification.json').write_text(json.dumps(verification,indent=2)+'\n');print(json.dumps(verification,ensure_ascii=False))
    views=[('midday','nave','正午  /  中殿与侧廊'),('morning','west-window','清晨  /  西窗'),('morning','court','清晨  /  庭院与山脊')]
    w,h=542,305; sheet=Image.new('RGB',(w*2+18,(h+36)*3+46),'#171919');d=ImageDraw.Draw(sheet)
    try: font=ImageFont.truetype('/System/Library/Fonts/STHeiti Light.ttc',17)
    except OSError:font=ImageFont.load_default(size=16)
    d.text((6,9),'上一版 · 烛夜',font=font,fill='#ccc3b7');d.text((w+12,9),'当前版 · 高窗',font=font,fill='#e6cf9f')
    for i,(mode,n,label) in enumerate(views):
        y=39+i*(h+36);d.text((6,y),label,font=font,fill='#c9c1b5');
        for c,src in enumerate((old[mode],run/('final-'+mode))):
            with Image.open(src/(n+'.png')) as im: sheet.paste(im.convert('RGB').resize((w,h),Image.Resampling.LANCZOS),(6+c*(w+6),y+26))
    sheet.save(docs/'preview.jpg',quality=92,subsampling=0)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for a in ('run','docs','suite'):p.add_argument(a,type=Path)
    a=p.parse_args();report(a.run,a.docs,a.suite)
