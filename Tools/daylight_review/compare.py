"""Make aligned image pairs (no grading / exposure normalization). Input: real packaged captures."""
import argparse
import json
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw


def measured(img, box):
    w,h=img.size
    crop=img.crop(tuple(round(v*d) for v,d in zip(box,(w,h,w,h))))
    rgb=np.asarray(crop,dtype=float)/255.
    # Display-referred Rec.709 luma (sRGB code values), not physical scene illuminance.
    y=(rgb@np.array([.2126,.7152,.0722]))*255.
    return {k:round(float(v),2) for k,v in zip(('p10','p50','p90'),np.percentile(y,[10,50,90]))}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ['a','b','out']: p.add_argument(k,type=Path)
    p.add_argument('--labels',nargs=2,default=['Before','After']);p.add_argument('shots',nargs='+');args=p.parse_args()
    meta={}; rows=[]
    for d in [args.a,args.b]:
        assert (d/'result.txt').read_text().startswith('PASS '),d
    assert (args.a/'renderer.txt').read_text()==(args.b/'renderer.txt').read_text(), 'renderer mismatch'
    assert (args.a/'views.csv').read_text()==(args.b/'views.csv').read_text(), 'camera mismatch'
    rois={'gate-room':{'door planks':(.626,.435,.707,.667),'threshold flags':(.567,.761,.732,.812),'window':(.509,.389,.535,.479)},
          'gate-entry':{'far wall':(.851,.49,.911,.639),'floor':(.477,.813,.586,.861)},
          'nave':{'pier':(.506,.314,.554,.552)},'court-control':{'facade':(.342,.456,.655,.673)}}
    for shot in args.shots:
        frames=[Image.open(d/(shot+'.png')).convert('RGB') for d in (args.a,args.b)]
        assert frames[0].size==frames[1].size
        meta[shot]={k:[measured(im,roi) for im in frames] for k,roi in rois.get(shot,{'image':(0,0,1,1)}).items()}
        row=Image.new('RGB',(1280,394),(21,23,26));draw=ImageDraw.Draw(row)
        for i,im in enumerate(frames):
            im.thumbnail((640,360),Image.Resampling.LANCZOS); row.paste(im,(640*i,0));draw.text((640*i+12,371),f'{args.labels[i]}  /  {shot}',fill=(238,240,244))
        rows.append(row)
    out=Image.new('RGB',(1280,394*len(rows)))
    for i,row in enumerate(rows):out.paste(row,(0,i*394))
    out.save(args.out,quality=94,subsampling=0);args.out.with_suffix('.json').write_text(json.dumps(meta,indent=2)+'\n')

if __name__=='__main__':main()
