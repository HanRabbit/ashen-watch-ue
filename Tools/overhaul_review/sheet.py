"""Contact sheet of one or two packaged galleries (Pillow only). Usage: sheet.py OUT.jpg DIR [DIR2] [--cols N]."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw

def names(root):
    return [s.split(',',1)[0] for s in (root/'views.csv').read_text().splitlines()
            if s and not s.startswith('#') and not s.startswith('settle')]

def main():
    p=argparse.ArgumentParser(); p.add_argument('out',type=Path); p.add_argument('dirs',type=Path,nargs='+')
    p.add_argument('--width',type=int,default=560); a=p.parse_args()
    views=names(a.dirs[0]); w=a.width; rows=[]
    for v in views:
        ims=[Image.open(d/(v+'.png')).convert('RGB') for d in a.dirs if (d/(v+'.png')).exists()]
        if not ims: continue
        h=round(w*ims[0].height/ims[0].width); row=Image.new('RGB',(w*len(a.dirs),h+22),'#151617'); dr=ImageDraw.Draw(row)
        for j,(d,im) in enumerate(zip(a.dirs,ims)):
            row.paste(im.resize((w,h),Image.Resampling.LANCZOS),(j*w,22)); dr.text((j*w+8,5),f'{d.parent.name}/{d.name}  |  {v}',fill='#e9e1cf')
        rows.append(row)
    sheet=Image.new('RGB',(rows[0].width,sum(r.height for r in rows))); y=0
    for r in rows: sheet.paste(r,(0,y)); y+=r.height
    a.out.parent.mkdir(parents=True,exist_ok=True); sheet.save(a.out,quality=88)
main()
