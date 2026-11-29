"""Make matched, ungraded old/new release strips from the gallery PNGs (ImageMagick)."""
from pathlib import Path
import argparse
import subprocess


def strip(root, dest, pairs):
    cmd = ['magick', 'montage', '-background', '#16191c', '-fill', '#ede9e0',
           '-font', 'Heiti-SC-Medium', '-pointsize', '18']
    for title, old, new, view in pairs:
        for version, name in [('旧版', old), ('新版', new)]:
            frame = root / name / (view + '.png')
            if not (frame.parent / 'result.txt').read_text().startswith('PASS'):
                raise ValueError(f'Incomplete review: {frame.parent}')
            cmd.extend(['-label', f'{title} · {version}', str(frame)])
    subprocess.run([*cmd, '-tile', '2x', '-geometry', '526x296+4+3', str(dest)], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    args = parser.parse_args()
    strip(args.run, args.run / 'light-comparison.jpg', [
        ('黄昏 · 院窗', 'old-dusk-on', 'new-final-dusk-on', 'court-pane'),
        ('入夜 · 门外', 'old-night-on', 'new-final-night-on', 'open-door'),
        ('提灯 · 室内', 'old-lamp-night-on', 'new-final-lamp-night-on', 'lantern-wall'),
        ('正午 · 西高窗', 'old-air-midday-off', 'new-final-air-midday-off', 'west-air'),
    ])
    strip(args.run, args.run / 'contact-comparison.jpg', [
        ('热食 · 备餐石', 'old-contact-midday-cooked', 'final-cook', 'meal'),
        ('教堂 · 箱盖支撑', 'old-crate-side-midday-off', 'new-crate-side-midday-off', 'crate-north'),
    ])
