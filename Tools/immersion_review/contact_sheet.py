"""Compare complete fixed camera routes from two signed packages (Pillow only)."""
import argparse, json, statistics
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageStat


def view_names(root):
    assert (root/'result.txt').read_text().startswith('PASS '), f'incomplete capture: {root}'
    return [s.split(',',1)[0] for s in (root/'views.csv').read_text().splitlines() if s and not s.startswith('#')]


def luma(im):
    h=im.convert('L').histogram(); n=sum(h); accum=0; ps=[.1,.5,.9,.99]; values=[]
    for i,count in enumerate(h):
        accum+=count
        while len(values)<len(ps) and accum>=ps[len(values)]*n: values.append(i)
    return dict(zip(('p10','p50','p90','p99'),values))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ['before','after','out']:parser.add_argument(k,type=Path)
    a=parser.parse_args(); names=view_names(a.before);assert names and names==view_names(a.after),'different view lists'
    for f in ['renderer.txt','views.csv']:assert (a.before/f).read_bytes()==(a.after/f).read_bytes(),f'view / rendering mismatch: {f}'
    a.out.mkdir(parents=True,exist_ok=True); metrics={};rows=[]
    for name in names:
        with Image.open(a.before/(name+'.png')) as b0,Image.open(a.after/(name+'.png')) as a0:
            b=b0.convert('RGB');c=a0.convert('RGB'); assert b.size==c.size,name
            diff=ImageChops.difference(b,c); assert diff.getbbox(),f'identical capture: {name}'
            metrics[name]={'size':b.size,'before_luma_8bit':luma(b),'after_luma_8bit':luma(c),'mean_abs_rgb_code':round(statistics.mean(ImageStat.Stat(diff).mean),3)}
            w=540;h=round(w*b.height/b.width);row=Image.new('RGB',(w*2,h+28),'#161818'); draw=ImageDraw.Draw(row);row.paste(b.resize((w,h),Image.Resampling.LANCZOS),(0,28));row.paste(c.resize((w,h),Image.Resampling.LANCZOS),(w,28));
            for j,label in enumerate(('BEFORE','AFTER')):draw.text((j*w+9,8),f'{label}   |   {name}   |   {b.width} x {b.height}',fill='#e9e1cf')
            rows.append(row)
    sheet=Image.new('RGB',(rows[0].width,sum(r.height for r in rows))); y=0
    for r in rows:sheet.paste(r,(0,y));y+=r.height
    sheet.save(a.out/'comparison.jpg',quality=90,subsampling=0);(a.out/'luma.json').write_text(json.dumps(metrics,indent=2)+'\n'); print(json.dumps(metrics))

if __name__=='__main__':main()
