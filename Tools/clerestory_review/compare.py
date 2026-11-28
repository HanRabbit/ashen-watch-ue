"""Measure matched, ungraded screenshots of two packaged builds (Pillow only)."""
import argparse, csv, json, math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps

# Fixed pixel-space study areas as fractions of the 16:9 nave plate.
NAVE={'unlit_stair':(.035,.28,.30,.55),'lit_paving':(.68,.72,.89,.91),'column_face':(.53,.35,.595,.62)}

def values(im):
    hist=im.convert('L').histogram(); n=sum(hist)
    def quant(q):
        cumulative=0
        for i,v in enumerate(hist):
            cumulative+=v
            if cumulative >= math.ceil(n*q):return i
    return {'mean':round(sum(i*v for i,v in enumerate(hist))/n,2), 'p10':quant(.1), 'p50':quant(.5),'p90':quant(.9),'p99':quant(.99),
            'black_0_5_pct':round(100*sum(hist[:6])/n,2),'hot_245_255_pct':round(100*sum(hist[245:])/n,2)}

def run(before,after,out,names):
    for src in (before,after):
        assert (src/'result.txt').read_text().startswith('PASS ')
    for file in ('views.csv','renderer.txt'):
        assert (before/file).read_bytes()==(after/file).read_bytes(),f'mismatched {file}'
    views=[r for r in csv.reader((before/'views.csv').open()) if r and not r[0].startswith('#')]
    indices={r[0]:i for i,r in enumerate(views)}
    clocks=[list(csv.DictReader((src/'view-streaming.csv').open())) for src in (before,after)]
    assert len(clocks[0])==len(clocks[1])==len(views)
    w,h=554,312
    sheet=Image.new('RGB',(w*2+18,(h+34)*len(names)+8),'#16191c'); d=ImageDraw.Draw(sheet); data={}
    font=ImageFont.load_default(size=17)
    for row,name in enumerate(names):
        i=indices[name];assert clocks[0][i]['day_phase']==clocks[1][i]['day_phase'],f'unmatched phase: {name}'
        data[name]={}
        for col,(src,tag) in enumerate(((before,'before'),(after,'after'))):
            with Image.open(src/(name+'.png')) as f: im=f.convert('RGB')
            assert im.size==(1280,720)
            val=values(im)
            if name=='nave':
                for label,rect in NAVE.items(): val[label]=values(im.crop(tuple(round(v*im.size[j%2]) for j,v in enumerate(rect))))
            data[name][tag]=val
            x,y=6+col*(w+6),row*(h+34)
            d.text((x,y+7),('VESPER' if col==0 else 'CLERESTORY')+'   /   '+name.upper(),font=font,fill='#d9cebd')
            sheet.paste(ImageOps.contain(im,(w,h),Image.Resampling.LANCZOS),(x,y+30))
    out.mkdir(parents=True,exist_ok=True);sheet.save(out/'comparison.jpg',quality=93,subsampling=0)
    (out/'luma.json').write_text(json.dumps({'description':'Rec.601 display code values from original 8-bit PNGs; not radiometric. Pixels below 6 / above 244 reported as percentages.', 'view_regions_normalized':NAVE,'views':data},indent=2)+'\n')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('before','after','out'):p.add_argument(k,type=Path)
    p.add_argument('views',nargs='+');a=p.parse_args();run(a.before,a.after,a.out,a.views)
