"""Make an ungraded art review: packaged morning portrait + close view and Metal PIE lamp-on view."""

import argparse
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("portraits", type=Path)
    p.add_argument("lantern", type=Path)
    p.add_argument("out", type=Path)
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    pane = Image.new("RGB", (1212, 740), "#161415")
    d = ImageDraw.Draw(pane)
    typ = ImageFont.truetype("/System/Library/Fonts/STHeiti Light.ttc", 19)

    def cell(path, box, size, xy, caption):
        im = Image.open(path).convert("RGB")
        iw, ih = im.size
        piece = im.crop(tuple(round(b * s) for b, s in zip(box, (iw, ih, iw, ih))))
        piece = piece.resize(size, Image.Resampling.LANCZOS)
        pane.paste(piece, xy)
        d.text((xy[0] + 4, xy[1] + size[1] + 7), caption, font=typ, fill="#dfd8cb")

    cell(
        a.portraits / "warden-robe.png",
        (0.28, 0, 0.73, 1),
        (552, 690),
        (10, 8),
        "门房晨光  ／  可玩包全身",
    )
    cell(
        a.portraits / "warden-hood.png",
        (0.0, 0.055, 1.0, 0.947),
        (630, 316),
        (572, 8),
        "帽缘与面巾  ／  可玩包正面",
    )
    cell(
        a.lantern / "stills/04_rmb_raised.png",
        (0.0, 0.095, 1.0, 0.929),
        (630, 316),
        (572, 378),
        "黄昏举灯  ／  Metal 实机输入回放",
    )
    pane.save(a.out / "umber-watchman.jpg", quality=95, subsampling=0)


if __name__ == "__main__":
    main()
