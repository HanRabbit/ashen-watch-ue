#!/usr/bin/env python3
"""Cheap capture-time identity. Release reporting also hashes these archived bytes in full."""
import json,sys
from pathlib import Path

def identity(app:Path):
    files=[app/'Contents/MacOS/AshenWatch',app.parent/'Play-ThreePlayable.command',*sorted(app.glob('**/Content/Paks/*'))]
    files=[p for p in files if p.is_file()]
    if not any(p.suffix=='.ucas' for p in files):raise ValueError('not a cooked archive')
    return {p.relative_to(app.parent).as_posix():{'inode':s.st_ino,'size':s.st_size,'mtime_ns':s.st_mtime_ns} for p in files for s in (p.stat(),)}
if __name__=='__main__': print(json.dumps(identity(Path(sys.argv[1])),sort_keys=True))
