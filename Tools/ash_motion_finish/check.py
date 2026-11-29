"""Check the actual mounts, render options and staged attacks in one packaged review."""
import csv
import json
import re
import sys
from pathlib import Path

project = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(project/'Tools/cinematic_review'))
from check_package import inspect_log


def check(root):
    dirs = [root/k for k in ('new-on-a', 'new-on-b', 'new-off-a', 'new-off-b', 'new-1080', 'new-1080-b', 'new-1080-c', 'new-1080-off', 'new-lit-gate-backlit', 'new-lit-west-air', 'global')]
    dirs += [root/'final'/k for k in ('day-on', 'day-off', 'grey-after', 'entry-after', 'live', 'walk', 'craft-on', 'craft-off')]
    identity = (dirs[0]/'archive-identity.json').read_bytes()
    summary = {}
    for directory in dirs:
        assert (directory/'archive-identity.json').read_bytes() == identity, directory
        passed = (directory/'result.txt').read_text().strip()
        assert passed.startswith('PASS '), (directory, passed)
        log = (directory/'game.log').read_text(errors='replace')
        audit = inspect_log(log, require_warden=True)
        assert 'ASH_SUSPENDED_DUST static_media=0 flake_quads=0' in log, directory
        assert 'ASH_GREY_DUST media=1 ambient_cards=0 lobes=2' in log, directory
        mount = re.search(r'ASH_THRESHOLD_CRAFT chapel_arris=(\d+) gatehouse_oak=(\d+) gatehouse_pins=(\d+) iron_slots=(\d+) missing_assets=(\d+)', log)
        if directory.name == 'craft-off':
            assert not mount, directory
        else:
            assert mount and mount.groups()[:3] == ('1','1','1') and int(mount[4]) >= 5 and mount[5] == '0', (directory,mount)
        summary[str(directory.relative_to(root))] = dict(result=passed, vsm_queue_warnings=audit['vsm_queue_warnings'])
    for directory in [root/name for name in ('new-1080','new-1080-b','new-1080-c','new-1080-off')]:
        assert 'fogPixelSize=15' in (directory/'renderer.txt').read_text().splitlines(), directory
    for name, expected in (('new-on-a','0'), ('global','1')):
        directory = root/name
        r=(directory/'renderer.txt').read_text().splitlines()
        rt=(directory/'raytracing.txt').read_text().splitlines()
        assert f'lumenHWRTSetting={expected}' in r and f'runtimeHWRT={expected}' in rt, (name,r,rt)
        assert all(k in r for k in ('fogPixelSize=10','fogDepthSlices=96','fogHistoryMissSamples=2')), (name,r)
    scene=root/'final/grey-after'
    with (scene/'poses.csv').open() as f: poses=list(csv.DictReader(f))
    files=list((scene/'film').glob('*.png'))
    assert len(poses) == len(files) == 121
    for kind in ('grey','black'):
        assert {0,3,4,5,6,9}.issubset({int(p[f'{kind}_mode']) for p in poses})
    assert 10 < max(int(p['live_particles']) for p in poses) <= 224
    for shot in ('live-warning','live-repel'):
        assert (root/'final/live'/f'{shot}.png').stat().st_size > 0
    return summary


if __name__=='__main__':
    print(json.dumps(check(Path(sys.argv[1])), indent=2))
