"""Make ungraded comparison images from the frozen before/after Metal captures."""
from pathlib import Path
from PIL import Image, ImageDraw
import argparse, csv, json
import numpy as np


def load(path):
    return Image.open(path).convert('RGB')


def luma(im):
    return np.asarray(im, dtype=np.float32) @ np.array([.2126, .7152, .0722])


def sheet(columns, rows, dest, width):
    samples = [[load(p) if isinstance(p, Path) else p for p in pictures] for pictures in rows]
    height = round(width*samples[0][0].height/samples[0][0].width)
    out = Image.new('RGB', ((width+3)*len(columns)-3, 30+(height+3)*len(rows)-3), '#101112')
    for j, col in enumerate(columns):
        ImageDraw.Draw(out).text((j*(width+3)+10,8),col,fill='#ebdfc9')
    for i,row in enumerate(samples):
        for j,im in enumerate(row):
            out.paste(im.resize((width,height),Image.Resampling.LANCZOS),(j*(width+3),30+i*(height+3)))
    out.save(dest,quality=91,subsampling=0)


def main(root,out):
    out.mkdir(parents=True, exist_ok=True)
    views=['gate-backlit','west-grazing']
    sheet(['Additional dust OFF','Additional dust ON'],[[root/f'day-{flag}'/(v+'.png') for flag in ('off','on')] for v in views],out/'suspended-air.jpg',640)
    load(root/'day-on/west-grazing.png').save(out/'chapel-light.jpg',quality=93,subsampling=0)
    shades = [load(root/f'grey-{period}/film/0025.png') for period in ('before','after')]
    sheet(['Previous finish','Graphite + suspended air'],[[im.crop((355,92,620,583)) for im in shades]],out/'grey.jpg',265)
    sheet(['Previous threshold','Seated threshold'],[[root/side/(v+'.png') for side in ('entry-reference','entry-after')] for v in ('west','south')],out/'contact.jpg',560)
    stats={'note':'All luminances are display-referred screenshot code values on a 0–255 scale, not lux or linear radiance.'}
    box=(483,255,505,303);stats['grey_robe_frame25']={'box':box,'mean_before_after':[round(float(luma(im.crop(box)).mean()),2) for im in shades]}
    regions={'gate-backlit':(230,175,620,510),'west-grazing':(595,370,785,555),'court-control':(180,90,380,240)}
    for name,box in regions.items():
        ys=[luma(load(root/f'day-{flag}'/(name+'.png')).crop(box)) for flag in ('off','on')];stats[name]={'box':box,'off_on':[round(float(y.mean()),2) for y in ys]}
    poses=list(csv.DictReader((root/'grey-after/poses.csv').open())); stats['grey_min_toe_cm']=round(min(float(p[col]) for p in poses for col in ('grey_L_toe_cm','grey_R_toe_cm')),2);stats['peak_skill_particles']=max(int(row['live_particles']) for row in poses)
    (out/'screens.json').write_text(json.dumps(stats,indent=2,ensure_ascii=False)+'\n')


if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('root',type=Path);ap.add_argument('out',type=Path);a=ap.parse_args();main(a.root,a.out)
