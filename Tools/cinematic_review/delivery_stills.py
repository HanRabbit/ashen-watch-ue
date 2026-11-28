#!/usr/bin/env python3
"""One ungraded release contact sheet, with its exact cooked source frames recorded."""
import argparse
import hashlib
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('out', type=Path)
    args = parser.parse_args()
    views = [('extra/crest-parapet.png', '01   THE EAST WALL', 'Morning / player eye height'),
             ('gallery/well.png', '02   THE COURTYARD', 'Morning / well and winch'),
             ('gallery/relief.png', '03   THE WEST DOOR', 'Morning / carved bell keeper'),
             ('gallery/nave.png', '04   THE NAVE', 'Morning / window shafts and stone'),
             ('extra/choir-hanging.png', '05   THE CHANCEL', 'Morning / hanging and wall candles'),
             ('player-film/walk-film/frames/00718.png', '06   ON FOOT', 'Dusk / actual shoulder camera and HUD')]
    w, h, cap = 480, 270, 44
    sheet = Image.new('RGB', (3 * w, 2 * (h + cap)), '#1a1e21')
    draw = ImageDraw.Draw(sheet)
    def font(size):
        try: return ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf', size)
        except OSError: return ImageFont.load_default()
    record = {}
    for i, (name, title, sub) in enumerate(views):
        source = args.run / name
        x, y = i % 3 * w, i // 3 * (h + cap)
        with Image.open(source) as im:
            if im.size != (1280, 720): raise ValueError(source)
            sheet.paste(im.convert('RGB').resize((w, h), Image.Resampling.LANCZOS), (x, y))
        draw.text((x + 9, y + h + 4), title, fill='#f3e8d5', font=font(14))
        draw.text((x + 9, y + h + 23), sub, fill='#c0c5c9', font=font(12))
        record[name] = hashlib.sha256(source.read_bytes()).hexdigest()
    args.out.mkdir(parents=True, exist_ok=True)
    sheet.save(args.out / 'release-stills.jpg', quality=94, subsampling=0)
    (args.out / 'release-stills.json').write_text(json.dumps({'capture': str(args.run.resolve()), 'sources_sha256': record}, indent=2) + '\n')


if __name__ == '__main__': main()
