#!/usr/bin/env python3
"""Verify the chapters were actually played in the packaged app, not only rendered."""
import json, re, sys
from pathlib import Path
root = Path(sys.argv[1]); log = (root/'game.log').read_text(errors='replace')
r = (root/'result.txt').read_text(encoding='utf-8-sig').strip(); assert r.startswith('PASS both errands via real controller input; night return, ledger first,'), r
marks = [tuple(map(int,m)) for m in re.findall(r'ASH_RELIEF_ROUTE mark=(\d+).*? signal=(\d+) ledger=(\d+)', log)]
assert marks and [m[0] for m in marks] == list(range(0,marks[-1][0]+1)), marks
stages = [(s,l) for _,s,l in marks]; cursor = 0
for pair in ((0,0),(0,1),(0,2),(0,3),(1,3),(2,3),(3,3)):
    cursor = stages.index(pair,cursor)+1
assert json.loads((root/'profile'/'checkpoint.json').read_text(encoding='utf-8-sig'))['completed'] is True
for shot in ('signal.png','hatch.png','handover.png','return.png'):
    assert (root/shot).read_bytes()[:8] == b'\x89PNG\r\n\x1a\n', shot
print(r)
