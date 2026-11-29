"""Export ungraded comparisons from a frozen Mac build, plus the exact ROI values."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def picture(path):
    with Image.open(path) as source:
        assert source.size == (1280, 720), path
        return source.convert('RGB')


def sheet(rows, labels, width, path):
    def sized(im):
        return im.resize((width, round(width * im.height / im.width)), Image.Resampling.LANCZOS)
    rows = [[sized(im) for im in row] for row in rows]
    heights = [max(im.height for im in row) for row in rows]
    result = Image.new('RGB', (len(labels) * (width + 3) - 3, 25 + sum(heights) + 3 * (len(rows) - 1)), '#121415')
    pen = ImageDraw.Draw(result)
    for i, label in enumerate(labels):
        pen.text((8 + i*(width + 3), 6), label, fill='#e4dfd5')
    y = 25
    for row, height in zip(rows, heights):
        for i, im in enumerate(row):
            result.paste(im, (i * (width + 3), y))
        y += height + 3
    result.save(path, quality=93, subsampling=0)


def measurements(im, region):
    pixels = np.asarray(im.crop(region), dtype=np.float32) @ [.2126, .7152, .0722]
    return round(float(np.mean(pixels)), 2)


def main(root, out):
    out.mkdir(parents=True, exist_ok=True)
    run = root / 'final'
    data = {'display_luma': '8-bit display-referred mean in an identical rectangle, not scene radiance', 'dust': {}}
    airy = []
    for name, region in [('gate-backlit', (230, 175, 620, 510)), ('west-grazing', (595, 370, 785, 555)), ('court-control', (180, 90, 380, 240))]:
        ims = [picture(run / f'day-{state}' / (name+'.png')) for state in ['off', 'on']]
        data['dust'][name] = dict(region=region, off=measurements(ims[0], region), on=measurements(ims[1], region))
        if name != 'court-control': airy.append(ims)
    sheet(airy, ['Additional dust off', 'Additional dust on'], 575, out/'apertures.jpg')
    picture(run/'day-on/west-air.png').save(out/'chapel.jpg', quality=94, subsampling=0)
    craft = [[picture(run / f'craft-{s}' / (name+'.png')) for s in ('off', 'on')] for name in ('chapel-arris', 'gatehouse-rivets')]
    sheet(craft, ['Original surface', 'Modelled edges and scan materials'], 550, out/'surfaces.jpg')
    poses = list(csv.DictReader((run/'grey-after/poses.csv').open()))
    data['stage'] = dict(frames=len(poses), peak_particles=max(int(p['live_particles']) for p in poses), min_toe_cm=min(float(p[k]) for p in poses for k in ('grey_L_toe_cm','grey_R_toe_cm')))
    (out/'visuals.json').write_text(json.dumps(data, indent=2)+'\n')

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('root', type=Path)
    ap.add_argument('output', type=Path)
    args=ap.parse_args()
    main(args.root, args.output)
